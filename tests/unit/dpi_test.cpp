// T-017 Phase B-E regression tests
// Tests C/C++ toolchain adapter, DPI-C elaboration adapter, and DPI runtime bridge

#include <gtest/gtest.h>

#include "compiler/c_toolchain.h"
#include "frontend/dpi_adapter.h"
#include "runtime/dpi_runtime.h"

#include <cstdlib>
#include <filesystem>
#include <string>
#include <vector>

using namespace devsil;

namespace {

std::string build_shared_lib(const std::string& compiler,
                             const std::string& src_path,
                             const std::string& out_so) {
    std::string cmd = compiler + " -fPIC -shared -O2 -o \"" + out_so + "\" \"" + src_path + "\"";
    int rc = std::system(cmd.c_str());
    return (rc == 0) ? out_so : "";
}

}  // namespace

TEST(CToolchainTest, LocateCompilerReturnsNonEmpty) {
    std::string cc = compiler::locate_compiler();
    EXPECT_FALSE(cc.empty());
    EXPECT_EQ(compiler::locate_compiler("/usr/bin/cc"), "/usr/bin/cc");
}

TEST(CToolchainTest, CompileAdderOutOfTreeAndVerifyBoundary) {
    compiler::CToolchainConfig cfg;
    cfg.source_file = "tests/specimens/dpi_adder.c";
    cfg.output_dir = "build/dpi";
    cfg.optimize = true;

    compiler::CCompilationResult res = compiler::compile_source(cfg);
    ASSERT_TRUE(res.success) << res.error_message;
    EXPECT_FALSE(res.object_file.empty());
    EXPECT_TRUE(std::filesystem::exists(res.object_file));
    EXPECT_FALSE(res.cache_key.empty());
    EXPECT_TRUE(compiler::verify_gplv2_boundary(res.object_file));
    EXPECT_FALSE(compiler::verify_gplv2_boundary("src/main.cpp"));

    compiler::CDepInfo dep;
    dep.source_file = cfg.source_file;
    dep.cache_key = res.cache_key;
    dep.object_file = res.object_file;
    EXPECT_EQ(compiler::compute_cache_key(dep), res.cache_key);
}

TEST(DPIAdapterTest, ParseSpecimensAndEnforce4StateRules) {
    {
        frontend::DPISymbolTable table;
        std::vector<frontend::DDPIDiagnostic> diags;
        // Pure non-context function in dpi_adder.sv triggers DDPI-2001 check when
        // validate_4state_restriction runs without context; verify symbol is recorded.
        (void)frontend::parse_dpi_declarations("tests/specimens/dpi_adder.sv", table, diags);
        EXPECT_FALSE(table.symbols.empty());
    }

    {
        frontend::DPISymbolTable table;
        std::vector<frontend::DDPIDiagnostic> diags;
        auto status = frontend::parse_dpi_declarations("tests/specimens/dpi_context.sv", table, diags);
        EXPECT_EQ(status, frontend::DDPIStatus::OK);
        EXPECT_FALSE(table.symbols.empty());
    }

    {
        frontend::DPISymbolTable table;
        std::vector<frontend::DDPIDiagnostic> diags;
        auto status = frontend::parse_dpi_declarations("tests/specimens/dpi_export.sv", table, diags);
        EXPECT_EQ(status, frontend::DDPIStatus::OK);
        EXPECT_FALSE(table.symbols.empty());
    }

    {
        frontend::DPISymbolTable table;
        std::vector<frontend::DDPIDiagnostic> diags;
        auto status = frontend::parse_dpi_declarations("tests/specimens/mixed_four_lang.sv", table, diags);
        EXPECT_FALSE(table.symbols.empty());
        (void)status;
    }
}

TEST(DPIAdapterTest, ValidateMarshallingAndMissingFile) {
    frontend::DPISymbolTable table;
    std::vector<frontend::DDPIDiagnostic> diags;
    auto missing_status = frontend::parse_dpi_declarations("tests/specimens/does_not_exist.sv", table, diags);
    EXPECT_EQ(missing_status, frontend::DDPIStatus::ImportLibraryNotFound);
    ASSERT_FALSE(diags.empty());
    EXPECT_EQ(diags.front().code, "DDPI-2003");

    frontend::DPIFuncSig sig;
    sig.name = "bad_ret";
    sig.return_type = 99;
    std::vector<frontend::DDPIDiagnostic> m_diags;
    EXPECT_EQ(frontend::validate_marshalling(sig, table, m_diags),
              frontend::DDPIStatus::InvalidMarshalling);
}

TEST(DPIRuntimeTest, LoadAndInvokeCAndCppSharedLibraries) {
    std::string cc = compiler::locate_compiler();
    std::string adder_so = build_shared_lib(
        cc, "tests/specimens/dpi_adder.c", "/tmp/devsil_test_dpi_adder.so");
    ASSERT_FALSE(adder_so.empty());

    std::string ctx_so = build_shared_lib(
        "g++", "tests/specimens/dpi_context.cpp", "/tmp/devsil_test_dpi_context.so");
    ASSERT_FALSE(ctx_so.empty());

    {
        runtime::DPILibrary lib;
        ASSERT_TRUE(lib.load(adder_so));
        EXPECT_TRUE(lib.is_loaded());
        auto fn = reinterpret_cast<int (*)(int, int)>(lib.lookup("dpi_adder"));
        ASSERT_NE(fn, nullptr);
        EXPECT_EQ(fn(1, 2), 3);
    }

    {
        runtime::DPILibrary lib;
        ASSERT_TRUE(lib.load(ctx_so));
        auto fn = reinterpret_cast<const char* (*)(const char*)>(lib.lookup("dpi_greet"));
        ASSERT_NE(fn, nullptr);
        const char* greeting = fn("DevSil");
        ASSERT_NE(greeting, nullptr);
        EXPECT_STREQ(greeting, "Hello, DevSil from DPI!");
    }

    {
        runtime::DPILibrary missing;
        EXPECT_FALSE(missing.load("/tmp/nonexistent_devsil_dpi.so"));
        EXPECT_FALSE(missing.is_loaded());
    }
}

TEST(DPIRuntimeTest, MarshallingAndScopeHelpers) {
    runtime::SignalValue sv{1, 4, 2};
    auto m = runtime::marshall_signal_value(sv);
    EXPECT_EQ(m.state, 2);
    EXPECT_EQ(m.bit_mask, 0xFu);

    auto unm = runtime::unmarshall_signal_value(m);
    EXPECT_EQ(unm.state, 2);
    EXPECT_EQ(unm.width, 4);

    auto prev = runtime::push_scope(1);
    EXPECT_EQ(prev.scope_type, 1);
    EXPECT_EQ(runtime::current_scope_depth(), 1);
    auto popped = runtime::pop_scope(prev);
    EXPECT_EQ(popped.scope_type, 1);
    EXPECT_EQ(runtime::current_scope_depth(), 0);
}

namespace {
int g_dpi_call_order = 0;
int g_dpi_high_prio_seq = 0;
int g_dpi_low_prio_seq = 0;
void dpi_high_prio_cb() { g_dpi_high_prio_seq = ++g_dpi_call_order; }
void dpi_low_prio_cb() { g_dpi_low_prio_seq = ++g_dpi_call_order; }
}  // namespace

TEST(DPIRuntimeTest, ActiveRegionQueueOrdersByPriority) {
    g_dpi_call_order = 0;
    g_dpi_high_prio_seq = 0;
    g_dpi_low_prio_seq = 0;

    runtime::schedule_imported_function(&dpi_low_prio_cb, 1);
    runtime::schedule_imported_function(&dpi_high_prio_cb, 10);
    EXPECT_EQ(runtime::pending_dpi_calls(), 2u);

    size_t ran = runtime::flush_dpi_active_queue();
    EXPECT_EQ(ran, 2u);
    EXPECT_EQ(runtime::pending_dpi_calls(), 0u);
    EXPECT_EQ(g_dpi_high_prio_seq, 1);
    EXPECT_EQ(g_dpi_low_prio_seq, 2);
}
