//------------------------------------------------------------------------------
// dependency_analyzer_test.cpp - T-008 Smart Rebuilds - Dependency Analyzer Tests
//
// Tests for build_dependency_dag and related functions.
// Gated by DEV_SIL_SMART_REBUILDS for testing real Slang AST traversal.
//------------------------------------------------------------------------------

#include <gtest/gtest.h>

#ifndef DEV_SIL_SMART_REBUILDS
#error "dependency_analyzer_test requires DEV_SIL_SMART_REBUILDS to be defined"
#endif

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "../src/frontend/adapter.h"
#include "compiler/dependency_analyzer.h"

namespace devsil::compiler::test
{

class DependencyAnalyzerTest : public ::testing::Test
{
protected:
    // Helper to verify cache key is valid SHA-256 hex
    static bool isValidSha256(const std::string& key)
    {
        if (key.length() != 64) return false;
        for (char c : key)
        {
            bool is_hex = (c >= '0' && c <= '9') ||
                         (c >= 'a' && c <= 'f');
            if (!is_hex) return false;
        }
        return true;
    }
};

TEST_F(DependencyAnalyzerTest, DepDAGStruct)
{
    DepDAG dag;
    dag.module_name = "top_module";
    dag.dependencies = {"sub1", "sub2"};
    dag.cache_key = "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef";

    EXPECT_EQ(dag.module_name, "top_module");
    EXPECT_EQ(dag.dependencies.size(), 2u);
    EXPECT_TRUE(isValidSha256(dag.cache_key));
}

TEST_F(DependencyAnalyzerTest, Sha256HexConsistent)
{
    std::string input = "test input string for hashing";
    auto hash1 = sha256_detail::hex(input);
    auto hash2 = sha256_detail::hex(input);

    EXPECT_EQ(hash1, hash2);
    EXPECT_TRUE(isValidSha256(hash1));
}

TEST_F(DependencyAnalyzerTest, Sha256HexDeterministic)
{
    // SHA-256 of "abc" is well-known
    auto hash = sha256_detail::hex("abc");
    // Known value: ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad
    EXPECT_EQ(hash, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
}

TEST_F(DependencyAnalyzerTest, Sha256HexDifferent)
{
    auto hash1 = sha256_detail::hex("input1");
    auto hash2 = sha256_detail::hex("input2");

    EXPECT_NE(hash1, hash2);
}

TEST_F(DependencyAnalyzerTest, BuildDependencyDagRealCompilation)
{
    // Finding 4: behavioral coverage against a real Slang compilation.
    // Self-contained design (temp file): hierarchy -> child instance.
    std::filesystem::path dir = std::filesystem::temp_directory_path() /
                                "devsil_dep_analyzer_test";
    std::filesystem::create_directories(dir);
    std::filesystem::path sv = dir / "dag_behavior.sv";
    {
        std::ofstream out(sv);
        out << "module hierarchy;\n"
               "    child u_child (.in(in), .out(out));\n"
               "endmodule\n"
               "\n"
               "module child #(parameter int WIDTH = 8) (\n"
               "    input  wire [WIDTH-1:0] in,\n"
               "    output wire [WIDTH-1:0] out\n"
               ");\n"
               "    assign out = in;\n"
               "endmodule\n";
    }

    auto adapter = devsil::frontend::create_adapter();
    ASSERT_NE(adapter, nullptr);
    auto unit = adapter->parse({sv.string()});
    ASSERT_FALSE(unit.modules.empty());

    auto* compilation = adapter->get_compilation();
    ASSERT_NE(compilation, nullptr);

    DepDAG dag = build_dependency_dag(*compilation, {unit.top_module_name});

    // DAG shape: top module name recorded, child dependency collected.
    EXPECT_EQ(dag.module_name, unit.top_module_name);
    EXPECT_EQ(dag.dependencies.size(), 1u);
    if (dag.dependencies.size() == 1)
    {
        EXPECT_EQ(dag.dependencies[0], "child");
    }
    // Key is valid SHA-256 hex and stable across repeated calls.
    EXPECT_TRUE(isValidSha256(dag.cache_key));
    DepDAG dag2 = build_dependency_dag(*compilation, {unit.top_module_name});
    EXPECT_EQ(dag.cache_key, dag2.cache_key);
    EXPECT_EQ(dag.dependencies, dag2.dependencies);

    // Key sensitivity: a different top module yields a different key.
    DepDAG dag_child = build_dependency_dag(*compilation, {"child"});
    EXPECT_NE(dag.cache_key, dag_child.cache_key);

    std::filesystem::remove_all(dir);
}

TEST_F(DependencyAnalyzerTest, BuildDependencyDagMissingModuleRecorded)
{
    // Missing module: no compilation available — call with a real compilation
    // but a nonexistent top name; the analyzer must record it as a dependency
    // rather than dropping it silently.
    std::filesystem::path dir = std::filesystem::temp_directory_path() /
                                "devsil_dep_analyzer_test2";
    std::filesystem::create_directories(dir);
    std::filesystem::path sv = dir / "tiny.sv";
    {
        std::ofstream out(sv);
        out << "module tiny;\nendmodule\n";
    }

    auto adapter = devsil::frontend::create_adapter();
    ASSERT_NE(adapter, nullptr);
    auto unit = adapter->parse({sv.string()});
    ASSERT_NE(adapter->get_compilation(), nullptr);

    DepDAG dag = build_dependency_dag(*adapter->get_compilation(), {"no_such_module"});
    EXPECT_EQ(dag.module_name, "no_such_module");
    EXPECT_EQ(dag.dependencies.size(), 1u);
    if (dag.dependencies.size() == 1)
    {
        EXPECT_EQ(dag.dependencies[0], "no_such_module");
    }

    std::filesystem::remove_all(dir);
}

} // namespace devsil::compiler::test