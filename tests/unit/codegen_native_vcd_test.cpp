// COMP-BACKEND-05 — T-009 Phase 5: native machine-code execution + VCD value
// check.
//
// Purpose: close the loop the mission test plan leaves open ("verify native
// code produces correct VCD output"). Phase 3 proved the .o/.s emit; Phase 4
// proved cache behavior; neither ever *ran* the machine code. This fixture
// links the emitted adder.o, drives it under known inputs, and checks the
// executed value against the expected a+b (the emitted .o's value lines are
// what a VCD writer would dump, so correct executed value = correct VCD
// value for this combinational design).
//
// Harness shape (kept tiny on purpose — ponytail):
//   1. Run the machine backend (O0) over the Phase-3 adder IR fixture
//      (a:2, b:2, sum:3 = a+b).
//   2. g++-link the emitted .o against a generated driver: the .o leaves
//      a/b/sum as undefined externals, so the driver's global definitions
//      are their storage; the driver writes known values into a/b, calls the
//      emitted tick function (ExternalLinkage, name == module name), and
//      dumps sum into a file the test reads.
//   3. The test compares the dumped sum against the expected a+b.
//
// Only compiled + registered when the machine backend target exists (LLVM
// build); otherwise the stub path never registers this test, so a host
// without LLVM stays green.
#include "../src/compiler/llvm_machine_emitter.h"
#include <gtest/gtest.h>
#include <filesystem>
#include <fstream>
#include <sstream>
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

// Mirrors Phase-3 adder fixture: a:2, b:2 inputs, sum:3 output, sum = a + b.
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
    cu.id = "adder_native_vcd_test";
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

// Generate the C++ driver: set a and b, call adder(), dump sum.
// nm on the emitted .o shows a/b/sum as UNDEFINED externals (U): the driver's
// definitions are the sole providers of that storage. The i2/i3 globals emit
// as 1-byte accesses; binding to the driver's 4-byte int storage is correct
// only on little-endian x86-64 for values < 256 — this fixture (widths 2/2/3)
// and target triple are pinned there.
// shortcut: driver globals are plain int; upgrade to uint8_t/uint32_t if a
// fixture ever exceeds 32 bits or a non-LE target triple is added.
std::string make_driver_src(const std::string& out_path)
{
    std::ostringstream s;
    s << "#include <cstdio>\n"
      << "#include <cstdint>\n"
      << "extern \"C\" void adder(void);\n"
      << "int a, b, sum;\n"
      << "int main() {\n"
      << "    a = 1; b = 2;\n"
      << "    adder();\n"
      << "    std::FILE* f = std::fopen(" << '"' << out_path << "\", \"w\");\n"
      << "    if (f == nullptr) return 2;\n"
      << "    std::fprintf(f, \"sum %d\\n\", sum);\n"
      << "    std::fclose(f);\n"
      << "    return 0;\n"
      << "}\n";
    return s.str();
}

// Link the emitted .o with the driver, run it, return the parsed "sum N"
// value or -1 on any failure.
long run_linked_driver(const fs::path& obj, const fs::path& workdir)
{
    fs::path driver_src = workdir / "driver.cpp";
    fs::path driver_exe = workdir / "driver";
    fs::path out_txt = workdir / "out.txt";

    {
        std::ofstream d(driver_src);
        d << make_driver_src(out_txt.string());
    }

    // shell-quote every interpolated path (mirrors verilator_engine.cc's
    // shell_quoted); no stderr suppression so a link failure shows its reason.
    auto q = [](const fs::path& p) { return "'" + p.string() + "'"; };
    std::string cmd = "g++ -std=c++17 -O0 -o " + q(driver_exe) + " "
                      + q(driver_src) + " " + q(obj) + " 2>&1";
    int rc = std::system(cmd.c_str());
    if (rc != 0)
        return -1;

    rc = std::system(q(driver_exe).c_str());
    if (rc != 0)
        return -1;

    std::ifstream in(out_txt);
    if (!in.is_open())
        return -1;
    std::string tag;
    long v = -1;
    in >> tag >> v;
    if (tag != "sum")
        return -1;
    return v;
}

// a=1, b=2 -> sum=3 (width-3 field holds 011).
const long k_a = 1;
const long k_b = 2;
long expected_sum() { return k_a + k_b; }

}  // namespace

TEST(CodegenNativeVcdTest, LinkedMachineCodeProducesCorrectVcdValue)
{
    auto emitter = devsil::compiler::create_llvm_machine_backend();
    CompileRequest req;
    req.ir = make_adder();
    req.options.target_triple = "x86_64-pc-linux-gnu";
    req.options.opt_level = 0;
    req.workdir = test_dir("devsil_codegen_p5").string();
    CompileResponse resp = emitter->compile(req);
    ASSERT_EQ(resp.status, CompileResponse::Status::Success)
        << "diags: " << resp.diagnostics.size()
        << (resp.diagnostics.empty() ? "" : "; first: " + resp.diagnostics[0].message);
    ASSERT_FALSE(resp.object_file.empty());
    ASSERT_TRUE(fs::exists(resp.object_file));

    long got = run_linked_driver(fs::path(resp.object_file),
                                 fs::path(req.workdir));
    ASSERT_GE(got, 0) << "link/run failed: obj=" << resp.object_file;
    EXPECT_EQ(got, expected_sum())
        << "linked machine code returned " << got
        << " for a=" << k_a << ",b=" << k_b
        << " (expected sum=" << expected_sum() << ")";
}
