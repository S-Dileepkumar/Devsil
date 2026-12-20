// COMP-BACKEND-05 — T-009 Phase 3: machine-codegen tests.
// Drives create_llvm_machine_backend() (real llvm::Module + PassBuilder)
// with the adder fixture from llvm_emitter_test, and compares O0 vs O3
// instruction counts on the emitted .s disassembly.
#include "../src/compiler/llvm_machine_emitter.h"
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
namespace fs = std::filesystem;

Expr make_var(std::string name, int width)
{
    Expr e;
    e.kind = devsil::ir::ExprKind::VarRef;
    e.width = width;
    e.name = std::move(name);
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

fs::path test_dir(const std::string& name)
{
    fs::path dir = fs::temp_directory_path() / name;
    fs::create_directories(dir);
    return dir;
}

CompileResponse run_level(int level, const std::string& sub)
{
    auto emitter = devsil::compiler::create_llvm_machine_backend();
    CompileRequest req;
    req.ir = make_adder();
    req.options.target_triple = "x86_64-pc-linux-gnu";
    req.options.opt_level = level;
    req.workdir = (test_dir("devsil_codegen_test") / sub).string();
    return emitter->compile(req);
}

// count instruction lines in the emitted .s (non-empty, non-comment)
size_t count_asm_instructions(const fs::path& s_path)
{
    std::ifstream in(s_path);
    std::string line;
    size_t n = 0;
    while (std::getline(in, line))
    {
        if (line.empty() || line[0] == ' ' || line[0] == '\t')
            continue;  // labels, directives, blanks
        ++n;
    }
    return n;
}

}  // namespace

TEST(CodegenTest, MachineBackendName)
{
    auto emitter = devsil::compiler::create_llvm_machine_backend();
    EXPECT_EQ(emitter->get_backend_name(), "llvm-machine");
}

TEST(CodegenTest, EmitsObjectAndAssembly)
{
    CompileResponse resp = run_level(0, "o0");
    ASSERT_EQ(resp.status, CompileResponse::Status::Success)
        << "diags: " << resp.diagnostics.size()
        << (resp.diagnostics.empty()
                ? ""
                : "; first: " + resp.diagnostics[0].message);
    ASSERT_FALSE(resp.object_file.empty());
    EXPECT_TRUE(fs::exists(resp.object_file));
    fs::path s_path = fs::path(resp.object_file);
    s_path.replace_extension(".s");
    EXPECT_TRUE(fs::exists(s_path));
    // x86-64 object: non-empty file is the sanity bar
    EXPECT_GT(fs::file_size(resp.object_file), 0u);
}

TEST(CodegenTest, O3HasNoMoreInstructionsThanO0)
{
    auto r0 = run_level(0, "o0");
    auto r3 = run_level(3, "o3");
    ASSERT_EQ(r0.status, CompileResponse::Status::Success)
        << (r0.diagnostics.empty() ? ""
                                   : "; first: " + r0.diagnostics[0].message);
    ASSERT_EQ(r3.status, CompileResponse::Status::Success)
        << (r3.diagnostics.empty() ? ""
                                   : "; first: " + r3.diagnostics[0].message);

    auto s0 = fs::path(r0.object_file); s0.replace_extension(".s");
    auto s3 = fs::path(r3.object_file); s3.replace_extension(".s");
    size_t n0 = count_asm_instructions(s0);
    size_t n3 = count_asm_instructions(s3);
    EXPECT_GT(n0, 0u);
    EXPECT_GE(n0, n3);
}

TEST(CodegenTest, UnknownVarRefFailsLoud)
{
    auto emitter = devsil::compiler::create_llvm_machine_backend();
    CompileUnit cu = make_adder();
    Expr bad = make_var("zz", 2);
    cu.modules.at("adder").procedural_blocks[0].body.clear();
    cu.modules.at("adder").procedural_blocks[0].body.push_back(
        std::make_unique<Stmt>(make_assign("sum", std::move(bad))));

    CompileRequest req;
    req.ir = std::move(cu);
    req.workdir = test_dir("devsil_codegen_bad").string();
    CompileResponse resp = emitter->compile(req);
    EXPECT_EQ(resp.status, CompileResponse::Status::Failed);
    bool named = false;
    for (const auto& d : resp.diagnostics)
        if (d.message.find("zz") != std::string::npos)
            named = true;
    EXPECT_TRUE(named);
}
