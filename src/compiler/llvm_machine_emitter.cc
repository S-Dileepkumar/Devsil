// COMP-BACKEND-05 — T-009 Phase 3: real LLVM machine-code emitter.
// Lowering mirrors llvm_emitter.cc, but builds a real llvm::Module,
// runs a PassBuilder pipeline at the requested opt_level, and emits
// an object file (+ .s for O0/O3 disassembly comparison).
// Compiled only under DEV_SIL_BACKEND_REAL.
#include "llvm_machine_emitter.h"
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <optional>

#include "llvm/IR/BasicBlock.h"
#include "llvm/IR/Constants.h"
#include "llvm/IR/IRBuilder.h"
#include "llvm/IR/LegacyPassManager.h"
#include "llvm/IR/Module.h"
#include "llvm/IR/Verifier.h"
#include "llvm/Passes/PassBuilder.h"
#include "llvm/Support/Error.h"
#include "llvm/Support/raw_ostream.h"
#include "llvm/Support/TargetSelect.h"
#include "llvm/MC/TargetRegistry.h"
#include "llvm/Target/TargetMachine.h"
#include "llvm/TargetParser/Host.h"
#include "llvm/TargetParser/TargetParser.h"

using devsil::ir::Diagnostic;
using devsil::ir::Expr;
using devsil::ir::IRModule;
using devsil::ir::Stmt;

namespace devsil {
namespace compiler {

namespace {

// width -1 (unbounded) → i32, the widest portable scalar (mirrors text emitter)
int iw(int width)
{
    return width > 0 ? width : 32;
}

}  // namespace

CompileResponse LlvmMachineEmitter::compile(const CompileRequest& req)
{
    CompileResponse resp;

    // static-link libs do not self-register targets; init once per compile
    // (the X86 Initialize* functions are idempotent)
    llvm::InitializeNativeTarget();
    llvm::InitializeNativeTargetAsmPrinter();
    llvm::InitializeNativeTargetAsmParser();

    auto mod_it = req.ir.modules.find(req.ir.top_module_name);
    if (mod_it == req.ir.modules.end())
    {
        resp.status = CompileResponse::Status::Failed;
        Diagnostic d;
        d.severity = Diagnostic::Severity::Error;
        d.message = "top module not found: '" + req.ir.top_module_name + "'";
        resp.diagnostics.push_back(std::move(d));
        return resp;
    }
    const IRModule& m = mod_it->second;

    if (req.options.opt_level < 0 || req.options.opt_level > 3)
    {
        resp.status = CompileResponse::Status::Failed;
        Diagnostic d;
        d.severity = Diagnostic::Severity::Error;
        d.message = "opt level out of range (0-3): "
                    + std::to_string(req.options.opt_level);
        resp.diagnostics.push_back(std::move(d));
        return resp;
    }

    // known signal names → widths (ports first, signals fill gaps)
    // Register both bare name and <module>.<name> (Slang adapter prefix).
    std::map<std::string, int> widths;
    for (const auto& p : m.ports) {
        widths.emplace(p.name, p.width);
        widths.emplace(m.name + "." + p.name, p.width);
    }
    for (const auto& s : m.signals) {
        widths.emplace(s.name, s.width);
        widths.emplace(m.name + "." + s.name, s.width);
    }

    auto fail = [&](std::string msg)
    {
        resp.status = CompileResponse::Status::Failed;
        Diagnostic d;
        d.severity = Diagnostic::Severity::Error;
        d.message = std::move(msg);
        resp.diagnostics.push_back(std::move(d));
    };

    // fail loud on any unknown signal in values or assignment targets
    std::function<void(const Expr*)> check_expr = [&](const Expr* e)
    {
        if (!e)
            return;
        if (e->kind == devsil::ir::ExprKind::VarRef && !widths.count(e->name))
            fail("unknown signal: '" + e->name + "'");
        if (e->kind == devsil::ir::ExprKind::Binary) {
            switch (e->op) {
            case '+': case '-': case '*': case '&': case '|': case '^': case '=':
                break;
            default:
                fail(std::string("unsupported binary operator in LLVM machine emitter: '") +
                     e->op + "'");
                break;
            }
        }
        check_expr(e->lhs.get());
        check_expr(e->rhs.get());
    };
    std::function<void(const Stmt&)> check_stmt = [&](const Stmt& s)
    {
        switch (s.kind)
        {
        case devsil::ir::StmtKind::Assign:
        case devsil::ir::StmtKind::NBA:
            if (!widths.count(s.target))
                fail("unknown signal: '" + s.target + "'");
            check_expr(s.value.get());
            break;
        case devsil::ir::StmtKind::If:
            check_expr(s.cond.get());
            if (s.then_stmt)
                check_stmt(*s.then_stmt);
            if (s.else_stmt)
                check_stmt(*s.else_stmt);
            break;
        case devsil::ir::StmtKind::Block:
            for (const auto& sub : s.sub)
                check_stmt(*sub);
            break;
        default:
            break;
        }
    };
    for (const auto& blk : m.procedural_blocks)
        for (const auto& st : blk.body)
            check_stmt(*st);
    if (resp.status == CompileResponse::Status::Failed)
        return resp;

    // ------------------------------------------------------------------
    // build real llvm::Module
    // ------------------------------------------------------------------
    llvm::LLVMContext ctx;
    auto mod = std::make_unique<llvm::Module>(m.name, ctx);
    mod->setTargetTriple(req.options.target_triple);
    llvm::IRBuilder<> b(ctx);

    // globals: ExternalLinkage so O3 DCE cannot erase simulated reads/writes
    std::map<std::string, llvm::GlobalVariable*> gvars;
    auto mk_global = [&](const std::string& name, int w) -> llvm::GlobalVariable*
    {
        llvm::GlobalVariable* gv = mod->getGlobalVariable(name);
        if (!gv)
        {
            // RAII override: owned by llvm::Module (mod), outlives this scope
            gv = new llvm::GlobalVariable(
                *mod, llvm::IntegerType::get(ctx, iw(w)), 0,
                llvm::GlobalValue::ExternalLinkage, nullptr, name);
        }
        gvars.emplace(name, gv);
        gvars.emplace(m.name + "." + name, gv);
        return gv;
    };
    for (const auto& p : m.ports)
        mk_global(p.name, p.width);
    for (const auto& s : m.signals)
        mk_global(s.name, s.width);

    // ExternalLinkage so O3 DCE cannot erase the simulated tick function
    // (internal linkage + no call sites = dropped, symbol unexportable)
    auto* fn = llvm::Function::Create(
        llvm::FunctionType::get(llvm::Type::getVoidTy(ctx), false),
        llvm::GlobalValue::ExternalLinkage, m.name, mod.get());
    auto* entry = llvm::BasicBlock::Create(ctx, "entry", fn);
    b.SetInsertPoint(entry);

    // value expression → LLVM value (type carries the result width)
    std::function<llvm::Value*(const Expr&)> emit_expr =
        [&](const Expr& e) -> llvm::Value*
    {
        switch (e.kind)
        {
        case devsil::ir::ExprKind::Const:
            return llvm::ConstantInt::get(
                llvm::IntegerType::get(ctx, iw(e.width)), e.const_val, true);
        case devsil::ir::ExprKind::VarRef:
            return b.CreateLoad(llvm::IntegerType::get(ctx, iw(e.width)),
                                gvars.at(e.name), e.name);
        case devsil::ir::ExprKind::Binary:
        {
            llvm::Value* l = emit_expr(*e.lhs);
            llvm::Value* r = emit_expr(*e.rhs);
            unsigned w = static_cast<unsigned>(iw(e.width));
            auto ty = llvm::IntegerType::get(ctx, w);
            if (l->getType()->getIntegerBitWidth() != w)
                l = b.CreateZExtOrTrunc(l, ty, "bin.lhs");
            if (r->getType()->getIntegerBitWidth() != w)
                r = b.CreateZExtOrTrunc(r, ty, "bin.rhs");
            if (e.op == '=')
                return b.CreateICmpEQ(l, r, "eq");
            switch (e.op)
            {
            case '+': return b.CreateAdd(l, r, "add");
            case '-': return b.CreateSub(l, r, "sub");
            case '*': return b.CreateMul(l, r, "mul");
            case '&': return b.CreateAnd(l, r, "and");
            case '|': return b.CreateOr(l, r, "or");
            case '^': return b.CreateXor(l, r, "xor");
            default:  return b.CreateAdd(l, r, "add");
            }
        }
        case devsil::ir::ExprKind::Unary:
        {
            llvm::Value* v = e.lhs ? emit_expr(*e.lhs) : b.getInt32(0);
            switch (e.op)
            {
            case '~': return b.CreateNot(v, "not");
            case '!':
                return b.CreateZExt(
                    b.CreateICmpEQ(v, llvm::ConstantInt::get(v->getType(), 0), "lnot.cmp"),
                    llvm::IntegerType::get(ctx, 1), "lnot");
            default:  return v;
            }
        }
        default:
            if (e.lhs)
                return emit_expr(*e.lhs);
            return b.getInt32(0);
        }
    };

    std::function<void(const Stmt&)> emit_stmt = [&](const Stmt& s)
    {
        switch (s.kind)
        {
        case devsil::ir::StmtKind::Assign:
        case devsil::ir::StmtKind::NBA:
        {
            llvm::Value* v = emit_expr(*s.value);
            unsigned tw = static_cast<unsigned>(iw(widths.at(s.target)));
            auto ttype = llvm::IntegerType::get(ctx, tw);
            if (v->getType()->getIntegerBitWidth() < tw)
                v = b.CreateZExt(v, ttype, "ext");
            else if (v->getType()->getIntegerBitWidth() > tw)
                v = b.CreateTrunc(v, ttype, "trunc");
            b.CreateStore(v, gvars.at(s.target));
            break;
        }
        case devsil::ir::StmtKind::If:
        {
            llvm::Value* c = emit_expr(*s.cond);
            if (c->getType()->getIntegerBitWidth() != 1)
                c = b.CreateTrunc(c, llvm::Type::getInt1Ty(ctx), "cond");
            auto* then_bb = llvm::BasicBlock::Create(ctx, "then", fn);
            auto* else_bb = llvm::BasicBlock::Create(ctx, "else", fn);
            auto* merge_bb = llvm::BasicBlock::Create(ctx, "if.end", fn);
            b.CreateCondBr(c, then_bb, else_bb);
            b.SetInsertPoint(then_bb);
            if (s.then_stmt)
                emit_stmt(*s.then_stmt);
            b.CreateBr(merge_bb);
            b.SetInsertPoint(else_bb);
            if (s.else_stmt)
                emit_stmt(*s.else_stmt);
            b.CreateBr(merge_bb);
            b.SetInsertPoint(merge_bb);
            break;
        }
        case devsil::ir::StmtKind::Block:
            for (const auto& sub : s.sub)
                emit_stmt(*sub);
            break;
        default:
            break;
        }
    };
    // Track internal shadow globals (__prev_<sig>) for sequential always_ff edge detection
    std::map<std::string, llvm::GlobalVariable*> prev_gvars;
    auto get_prev_global = [&](const std::string& sig_name, unsigned w) -> llvm::GlobalVariable*
    {
        auto it = prev_gvars.find(sig_name);
        if (it != prev_gvars.end()) return it->second;
        auto* ty = llvm::IntegerType::get(ctx, w);
        auto* gv = new llvm::GlobalVariable(
            *mod, ty, false, llvm::GlobalValue::InternalLinkage,
            llvm::ConstantInt::get(ty, 0), "__prev_" + sig_name);
        prev_gvars.emplace(sig_name, gv);
        return gv;
    };

    for (const auto& blk : m.procedural_blocks)
    {
        if (blk.type == devsil::ir::BlockType::AlwaysFF && !blk.events.empty())
        {
            llvm::Value* any_edge = b.getInt1(false);
            std::vector<std::pair<llvm::GlobalVariable*, llvm::Value*>> updates;
            for (const auto& ev : blk.events)
            {
                auto git = gvars.find(ev.signal);
                if (git == gvars.end()) continue;
                llvm::GlobalVariable* cur_gv = git->second;
                auto* ty = cur_gv->getValueType();
                unsigned w = ty->getIntegerBitWidth();
                llvm::GlobalVariable* prev_gv = get_prev_global(ev.signal, w);
                llvm::Value* cur_val = b.CreateLoad(ty, cur_gv, "cur");
                llvm::Value* prev_val = b.CreateLoad(ty, prev_gv, "prev");
                llvm::Value* zero = llvm::ConstantInt::get(ty, 0);
                llvm::Value* cur_nz = b.CreateICmpNE(cur_val, zero, "cur.nz");
                llvm::Value* prev_nz = b.CreateICmpNE(prev_val, zero, "prev.nz");
                llvm::Value* edged = nullptr;
                if (ev.edge == devsil::ir::Edge::Pos)
                    edged = b.CreateAnd(b.CreateNot(prev_nz), cur_nz, "posedge");
                else if (ev.edge == devsil::ir::Edge::Neg)
                    edged = b.CreateAnd(prev_nz, b.CreateNot(cur_nz), "negedge");
                else
                    edged = b.CreateICmpNE(prev_val, cur_val, "edge");
                any_edge = b.CreateOr(any_edge, edged, "any_edge");
                updates.emplace_back(prev_gv, cur_val);
            }

            auto* ff_body_bb = llvm::BasicBlock::Create(ctx, "ff.body", fn);
            auto* ff_done_bb = llvm::BasicBlock::Create(ctx, "ff.done", fn);
            b.CreateCondBr(any_edge, ff_body_bb, ff_done_bb);
            b.SetInsertPoint(ff_body_bb);
            for (const auto& st : blk.body)
                emit_stmt(*st);
            b.CreateBr(ff_done_bb);
            b.SetInsertPoint(ff_done_bb);
            for (const auto& [pgv, cval] : updates)
                b.CreateStore(cval, pgv);
        }
        else
        {
            for (const auto& st : blk.body)
                emit_stmt(*st);
        }
    }
    b.CreateRetVoid();

    std::string vlog;
    llvm::raw_string_ostream vros(vlog);
    if (llvm::verifyModule(*mod, &vros))
    {
        fail("IR verification failed:\n" + vlog);
        return resp;
    }

    // ------------------------------------------------------------------
    // target machine + PassBuilder at the requested opt_level
    // ------------------------------------------------------------------
    std::string terr;
    auto target = llvm::TargetRegistry::lookupTarget(
        req.options.target_triple, terr);
    if (!target)
    {
        fail("no target for '" + req.options.target_triple + "': " + terr);
        return resp;
    }
    llvm::TargetOptions topts;
    auto cg_level = req.options.opt_level == 0
                       ? llvm::CodeGenOptLevel::None
                       : llvm::CodeGenOptLevel::Aggressive;
    // RAII override: createTargetMachine returns a caller-owned raw pointer
    std::unique_ptr<llvm::TargetMachine> tm(target->createTargetMachine(
        req.options.target_triple, llvm::sys::getHostCPUName(), "",
        topts, llvm::Reloc::PIC_, std::nullopt, cg_level));
    if (!tm)
    {
        fail("failed to create target machine for '"
             + req.options.target_triple + "'");
        return resp;
    }

    llvm::PipelineTuningOptions pto;
    pto.LoopInterleaving = req.options.opt_level >= 2;
    pto.LoopVectorization = req.options.opt_level >= 2;
    pto.SLPVectorization = req.options.opt_level >= 3;
    llvm::LoopAnalysisManager lam;
    llvm::FunctionAnalysisManager fam;
    llvm::CGSCCAnalysisManager cgam;
    llvm::ModuleAnalysisManager mam;
    llvm::PassBuilder pb(tm.get(), pto);
    // canonical opt.cpp wiring: register analyses, then cross-link proxies
    pb.registerModuleAnalyses(mam);
    pb.registerCGSCCAnalyses(cgam);
    pb.registerFunctionAnalyses(fam);
    pb.registerLoopAnalyses(lam);
    pb.crossRegisterProxies(lam, fam, cgam, mam);
    // pipeline per requested level (O0-profile for -O0; 1-3 use per-level
    // profiles; the mission compares O0 vs O3 instruction counts)
    llvm::ModulePassManager mpm;
    if (req.options.opt_level == 0)
        mpm = pb.buildO0DefaultPipeline(llvm::OptimizationLevel::O0);
    else
    {
        llvm::OptimizationLevel lvl;
        switch (req.options.opt_level)
        {
        case 1:  lvl = llvm::OptimizationLevel::O1; break;
        case 2:  lvl = llvm::OptimizationLevel::O2; break;
        default: lvl = llvm::OptimizationLevel::O3; break;
        }
        mpm = pb.buildLTODefaultPipeline(lvl, nullptr);
    }
    mpm.run(*mod, mam);

    // ------------------------------------------------------------------
    // emit object file (+ .s disassembly for O0/O3 comparison)
    // ------------------------------------------------------------------
    std::filesystem::path obj =
        std::filesystem::path(req.workdir) / (m.name + ".o");
    std::error_code ec;
    std::filesystem::create_directories(obj.parent_path(), ec);

    auto emit_to = [&](const std::filesystem::path& path,
                       llvm::CodeGenFileType ftype) -> bool
    {
        std::error_code fec;
        llvm::raw_fd_ostream out(path.string(), fec);
        if (fec)
        {
            fail("cannot open: " + path.string() + " (" + fec.message() + ")");
            return false;
        }
        llvm::legacy::PassManager cpm;
        if (tm->addPassesToEmitFile(cpm, out, nullptr, ftype))
        {
            fail("target cannot emit this file type");
            return false;
        }
        cpm.run(*mod);
        out.flush();
        return true;
    };

    if (!emit_to(obj, llvm::CodeGenFileType::ObjectFile))
        return resp;

    std::filesystem::path asm_path = obj;
    asm_path.replace_extension(".s");
    if (!emit_to(asm_path, llvm::CodeGenFileType::AssemblyFile))
        return resp;

    resp.object_file = obj.string();
    resp.status = CompileResponse::Status::Success;
    return resp;
}

std::unique_ptr<IBackendEmitter> create_llvm_machine_backend()
{
    return std::make_unique<LlvmMachineEmitter>();
}

}  // namespace compiler
}  // namespace devsil
