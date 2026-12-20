// COMP-BACKEND-02 — T-009 Phase 1: LLVM IR text (.ll) emitter tests.
// Emits LLVM IR as text with no LLVM linkage; machine-code phase (Phase 3)
// adds toolchain-dependent lowering under DEV_SIL_BACKEND_REAL.
#include "../src/compiler/llvm_emitter.h"
#include <gtest/gtest.h>
#include <filesystem>
#include <fstream>
#include <string>

namespace {

using devsil::ir::CompileUnit;
using devsil::ir::Expr;
using devsil::ir::ProceduralBlock;
using devsil::ir::Stmt;
using devsil::compiler::CompileRequest;
using devsil::compiler::CompileResponse;
using devsil::compiler::LlvmTextEmitter;
namespace fs = std::filesystem;

Expr make_var(std::string name, int width)
{
    Expr e;
    e.kind = devsil::ir::ExprKind::VarRef;
    e.width = width;
    e.name = std::move(name);
    return e;
}

Expr make_const(uint64_t value, int width)
{
    Expr e;
    e.kind = devsil::ir::ExprKind::Const;
    e.width = width;
    e.const_val = value;
    return e;
}

Expr make_bin(char op, Expr lhs, Expr rhs, int width)
{
    Expr e;
    e.kind = devsil::ir::ExprKind::Binary;
    e.width = width;
    e.op = op;
    e.lhs = std::make_unique<Expr>(std::move(lhs));
    e.rhs = std::make_unique<Expr>(std::move(rhs));
    return e;
}

Stmt make_assign(std::string target, Expr value)
{
    Stmt s;
    s.kind = devsil::ir::StmtKind::Assign;
    s.target = std::move(target);
    s.value = std::make_unique<Expr>(std::move(value));
    return s;
}

// adder: a:2, b:2 inputs, sum:3 output; always_comb: sum <= a + b
CompileUnit make_adder()
{
    devsil::ir::IRModule m;
    m.name = "adder";

    devsil::ir::PortDef pa; pa.name = "a"; pa.width = 2;
    devsil::ir::PortDef pb; pb.name = "b"; pb.width = 2;
    devsil::ir::PortDef ps; ps.name = "sum"; ps.width = 3;
    ps.direction = devsil::ir::PortDef::Output;
    m.ports = { pa, pb, ps };

    ProceduralBlock blk;
    blk.type = devsil::ir::BlockType::AlwaysComb;
    blk.sensitivity_list = { "a", "b" };
    Expr add = make_bin('+', make_var("a", 2), make_var("b", 2), 2);
    blk.body.push_back(std::make_unique<Stmt>(make_assign("sum", std::move(add))));
    m.procedural_blocks.push_back(std::move(blk));

    CompileUnit cu;
    cu.id = "adder_test";
    cu.top_module_name = "adder";
    cu.modules.emplace("adder", std::move(m));
    return cu;
}

fs::path test_dir()
{
    fs::path dir = fs::temp_directory_path() / "devsil_llvm_emitter_test";
    fs::create_directories(dir);
    return dir;
}

std::string read_file(const fs::path& p)
{
    std::ifstream in(p);
    return std::string((std::istreambuf_iterator<char>(in)),
                       std::istreambuf_iterator<char>());
}

}  // namespace

TEST(LlvmEmitterTest, EmitsTripleAndGlobals)
{
    CompileRequest req;
    req.ir = make_adder();
    req.options.target_triple = "x86_64-pc-linux-gnu";
    req.options.opt_level = 1;
    req.workdir = test_dir().string();

    LlvmTextEmitter emitter;
    CompileResponse resp = emitter.compile(req);

    ASSERT_EQ(resp.status, CompileResponse::Status::Success)
        << "diags: " << resp.diagnostics.size();
    EXPECT_EQ(emitter.get_backend_name(), "llvm-text");
    ASSERT_FALSE(resp.object_file.empty());
    EXPECT_EQ(resp.object_file,
              (test_dir() / "adder.ll").string());

    std::string text = read_file(resp.object_file);
    EXPECT_NE(text.find("target triple = \"x86_64-pc-linux-gnu\""), std::string::npos);
    EXPECT_NE(text.find("@sum = global i3 0"), std::string::npos);
    EXPECT_NE(text.find("@a = global i2 0"), std::string::npos);
    EXPECT_NE(text.find("define void @adder"), std::string::npos);
}

TEST(LlvmEmitterTest, LowersAddWithStore)
{
    CompileRequest req;
    req.ir = make_adder();
    req.workdir = test_dir().string();

    LlvmTextEmitter emitter;
    CompileResponse resp = emitter.compile(req);
    ASSERT_EQ(resp.status, CompileResponse::Status::Success);

    std::string text = read_file(resp.object_file);
    EXPECT_NE(text.find("add i2"), std::string::npos);
    // value i2 (unsigned SV logic) stored into i3 target → zext, then store i3
    EXPECT_NE(text.find("zext i2"), std::string::npos);
    EXPECT_NE(text.find("store i3"), std::string::npos);
}

TEST(LlvmEmitterTest, LowersIfToConditionalBranch)
{
    CompileUnit cu = make_adder();
    // Replace block body: if (a == 1) b <= 5;
    Expr cond = make_bin('=', make_var("a", 2), make_const(1, 2), 2);
    Stmt ifst;
    ifst.kind = devsil::ir::StmtKind::If;
    ifst.cond = std::make_unique<Expr>(std::move(cond));
    ifst.then_stmt =
        std::make_unique<Stmt>(make_assign("b", make_const(5, 2)));
    cu.modules.at("adder").procedural_blocks[0].body.clear();
    cu.modules.at("adder").procedural_blocks[0].body.push_back(
        std::make_unique<Stmt>(std::move(ifst)));

    CompileRequest req;
    req.ir = std::move(cu);
    req.workdir = test_dir().string();

    LlvmTextEmitter emitter;
    CompileResponse resp = emitter.compile(req);
    ASSERT_EQ(resp.status, CompileResponse::Status::Success);

    std::string text = read_file(resp.object_file);
    EXPECT_NE(text.find("icmp eq i2"), std::string::npos);
    EXPECT_NE(text.find("br i1"), std::string::npos);
}

TEST(LlvmEmitterTest, UnknownVarRefFailsLoud)
{
    CompileUnit cu = make_adder();
    Expr bad = make_var("zz", 2);
    cu.modules.at("adder").procedural_blocks[0].body.clear();
    cu.modules.at("adder").procedural_blocks[0].body.push_back(
        std::make_unique<Stmt>(make_assign("sum", std::move(bad))));

    CompileRequest req;
    req.ir = std::move(cu);
    req.workdir = test_dir().string();

    LlvmTextEmitter emitter;
    CompileResponse resp = emitter.compile(req);
    ASSERT_EQ(resp.status, CompileResponse::Status::Failed);
    bool named = false;
    for (const auto& d : resp.diagnostics)
    {
        if (d.message.find("zz") != std::string::npos)
        {
            named = true;
            break;
        }
    }
    EXPECT_TRUE(named);
}

TEST(LlvmEmitterTest, MissingTopModuleFails)
{
    CompileRequest req;
    req.ir = make_adder();
    req.ir.top_module_name = "nope";
    req.workdir = test_dir().string();

    LlvmTextEmitter emitter;
    CompileResponse resp = emitter.compile(req);
    EXPECT_EQ(resp.status, CompileResponse::Status::Failed);
    EXPECT_FALSE(resp.diagnostics.empty());
}
