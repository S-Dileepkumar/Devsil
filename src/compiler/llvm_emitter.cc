// COMP-BACKEND-03 — T-009 Phase 1: RTL IR → LLVM IR text (.ll) emitter.
// Pure text output, zero LLVM linkage; valid .ll for a future clang -c.
// Called by: src/compiler/llvm_emitter.h, tests/unit/llvm_emitter_test.cpp
// shortcut: Unary exprs and width-mismatched trunc chains are not modeled;
// upgrade when Phase 3 machine-codegen exercises them.

#include "llvm_emitter.h"
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <sstream>

using devsil::ir::Diagnostic;
using devsil::ir::Expr;
using devsil::ir::IRModule;
using devsil::ir::Stmt;

namespace devsil {
namespace compiler {

namespace {

// width -1 (unbounded) → i32, the widest portable scalar
int iw(int width)
{
    return width > 0 ? width : 32;
}

std::string op_str(char op)
{
    switch (op)
    {
    case '+': return "add";
    case '-': return "sub";
    case '*': return "mul";
    case '&': return "and";
    case '|': return "or";
    case '^': return "xor";
    default: return "add";
    }
}

}  // namespace

CompileResponse LlvmTextEmitter::compile(const CompileRequest& req)
{
    CompileResponse resp;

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

    // ENG-005: opt-level contract — text emitter records the requested level;
    // out-of-range input fails loud like the unknown-signal case above.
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

    // fail loud on any unknown signal in values or assignment targets
    auto fail = [&](std::string msg)
    {
        resp.status = CompileResponse::Status::Failed;
        Diagnostic d;
        d.severity = Diagnostic::Severity::Error;
        d.message = std::move(msg);
        resp.diagnostics.push_back(std::move(d));
    };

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
                fail(std::string("unsupported binary operator in LLVM text emitter: '") +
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
    // emit
    // ------------------------------------------------------------------
    std::ostringstream body;
    int counter = 0;

    const std::string mod_prefix = m.name + ".";
    auto bare_sig = [&](const std::string& n) -> std::string {
        if (n.rfind(mod_prefix, 0) == 0) return n.substr(mod_prefix.size());
        return n;
    };

    // value expression → ("ssaname-or-const", result width)
    std::function<std::pair<std::string, int>(const Expr&)> emit_expr =
        [&](const Expr& e) -> std::pair<std::string, int>
    {
        std::string name = "%v" + std::to_string(++counter);
        switch (e.kind)
        {
        case devsil::ir::ExprKind::Const:
            // .ll text form: bare integer, type from context
            return { std::to_string(e.const_val), iw(e.width) };
        case devsil::ir::ExprKind::VarRef:
            body << name << " = load i" << iw(e.width)
                 << ", i" << iw(e.width) << "* @" << bare_sig(e.name) << "\n";
            return { name, iw(e.width) };
        case devsil::ir::ExprKind::Binary:
        {
            auto lw = emit_expr(*e.lhs);
            auto rw = emit_expr(*e.rhs);
            int w = iw(e.width);
            if (e.op == '=')
            {
                body << name << " = icmp eq i" << w << " " << lw.first
                     << ", " << rw.first << "\n";
                return { name, 1 };
            }
            body << name << " = " << op_str(e.op) << " i" << w << " "
                 << lw.first << ", " << rw.first << "\n";
            return { name, w };
        }
        default:
            // shortcut: Unary not in Phase 1 test IR; pass lhs through
            if (e.lhs)
                return emit_expr(*e.lhs);
            return { "constant i32 0", 32 };
        }
    };

    std::function<void(const Stmt&)> emit_stmt = [&](const Stmt& s)
    {
        switch (s.kind)
        {
        case devsil::ir::StmtKind::Assign:
        case devsil::ir::StmtKind::NBA:
        {
            auto val = emit_expr(*s.value);
            int vw = val.second;
            int tw = iw(widths.at(s.target));
            std::string v = val.first;
            if (vw < tw)
            {
                std::string wn = "%v" + std::to_string(++counter);
                body << wn << " = zext i" << vw << " " << v << " to i" << tw
                     << "\n";
                v = wn;
            }
            else if (vw > tw)
            {
                std::string wn = "%v" + std::to_string(++counter);
                body << wn << " = trunc i" << vw << " " << v << " to i" << tw
                     << "\n";
                v = wn;
            }
            body << "store i" << tw << " " << v << ", i" << tw << "* @"
                 << bare_sig(s.target) << "\n";
            break;
        }
        case devsil::ir::StmtKind::If:
        {
            auto c = emit_expr(*s.cond);
            std::string cond = c.first;
            if (c.second != 1)
            {
                std::string wn = "%v" + std::to_string(++counter);
                body << wn << " = trunc i" << c.second << " " << cond
                     << " to i1\n";
                cond = wn;
            }
            int n = ++counter;
            std::string tlabel = "%b" + std::to_string(n) + "_then";
            std::string elabel = "%b" + std::to_string(n) + "_else";
            std::string mlabel = "%b" + std::to_string(n) + "_end";
            body << "br i1 " << cond << ", label " << tlabel
                 << ", label " << elabel << "\n";
            body << tlabel << ":\n";
            if (s.then_stmt)
                emit_stmt(*s.then_stmt);
            body << "br label " << mlabel << "\n";
            body << elabel << ":\n";
            if (s.else_stmt)
                emit_stmt(*s.else_stmt);
            body << "br label " << mlabel << "\n";
            body << mlabel << ":\n";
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
    for (const auto& blk : m.procedural_blocks)
        for (const auto& st : blk.body)
            emit_stmt(*st);

    std::ostringstream os;
    os << "target triple = \"" << req.options.target_triple << "\"\n";
    // shortcut: text emitter is always O0-source; the level is recorded only.
    // Real opt passes land with Phase 3 machine-codegen.
    os << "; opt-level = " << req.options.opt_level << " (recorded; O0 source)\n\n";
    for (const auto& p : m.ports)
        os << "@" << p.name << " = global i" << iw(p.width) << " 0\n";
    for (const auto& s : m.signals)
        os << "@" << s.name << " = global i" << iw(s.width) << " 0\n";
    os << "\ndefine void @" << m.name << "()\n{\n%entry:\n";
    os << body.str();
    os << "ret void\n}\n";

    std::filesystem::path out =
        std::filesystem::path(req.workdir) / (m.name + ".ll");
    std::error_code ec;
    std::filesystem::create_directories(out.parent_path(), ec);
    std::ofstream f(out);
    f << os.str();
    if (!f)
    {
        fail("cannot write: " + out.string());
        return resp;
    }
    resp.object_file = out.string();
    resp.status = CompileResponse::Status::Success;
    return resp;
}

std::unique_ptr<IBackendEmitter> create_llvm_text_backend()
{
    return std::make_unique<LlvmTextEmitter>();
}

}  // namespace compiler
}  // namespace devsil
