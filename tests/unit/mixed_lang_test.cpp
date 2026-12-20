// T-010 — mixed-language support tests (Verilog-via-Slang routing).
// Parses the mixed_top.sv + mixed_sub.v specimen pair and checks the
// unified-IR contract: both modules land in one CompileUnit, each tagged
// with its defining language, and the cross-language instantiation links.
#include "../src/frontend/adapter.h"
#include <gtest/gtest.h>
#include <filesystem>
#include <string>

namespace {

namespace fs = std::filesystem;
using devsil::frontend::create_adapter;
using devsil::ir::HdlLang;

// Project root = the directory that contains tests/specimens (mirror of
// the native_verilator_parity_test discovery pattern).
fs::path project_root()
{
    fs::path p = fs::current_path();
    while (!p.empty() && !fs::exists(p / "tests" / "specimens"))
        p = p.parent_path();
    return p;
}

}  // namespace

TEST(MixedLangTest, MixedSpecimenParsesIntoUnifiedIr)
{
    auto adapter = create_adapter();
    ASSERT_NE(adapter, nullptr);
    if (adapter->get_version() == "stub")
        GTEST_SKIP() << "mixed-language parse needs the real Slang frontend";

    const auto root = project_root();
    std::string top = (root / "tests/specimens/mixed_top.sv").string();
    std::string sub = (root / "tests/specimens/mixed_sub.v").string();
    ASSERT_TRUE(fs::exists(top));
    ASSERT_TRUE(fs::exists(sub));

    auto unit = adapter->parse({top, sub});
    ASSERT_EQ(unit.top_module_name, "mixed_top")
        << "diags: " << unit.diagnostics.size();

    // Both modules live in the same CompileUnit regardless of language.
    ASSERT_TRUE(unit.modules.count("mixed_top"));
    ASSERT_TRUE(unit.modules.count("mixed_sub"));

    // T-010 Phase 1: per-module language tags by defining source file.
    EXPECT_EQ(unit.modules.at("mixed_top").lang, HdlLang::SystemVerilog);
    EXPECT_EQ(unit.modules.at("mixed_sub").lang, HdlLang::Verilog);

    // T-010 Phase 3: cross-language binding — the .sv top instantiates the
    // .v child; the child module is linked from the parent.
    const auto& topmod = unit.modules.at("mixed_top");
    ASSERT_FALSE(topmod.instances.empty());
    EXPECT_EQ(topmod.instances[0].module_ref, "mixed_sub");
    EXPECT_EQ(topmod.child_modules.at("u_sub"),
              &unit.modules.at("mixed_sub"));

    // Port width survives the language boundary.
    const auto& submod = unit.modules.at("mixed_sub");
    ASSERT_FALSE(submod.ports.empty());
    EXPECT_EQ(submod.ports[0].width, 8);
}

// A pure-Verilog file (no SV present) still tags every module Verilog.
TEST(MixedLangTest, PureVerilogFileTagsVerilog)
{
    auto adapter = create_adapter();
    ASSERT_NE(adapter, nullptr);
    if (adapter->get_version() == "stub")
        GTEST_SKIP() << "mixed-language parse needs the real Slang frontend";

    const auto root = project_root();
    std::string sub = (root / "tests/specimens/mixed_sub.v").string();
    auto unit = adapter->parse({sub});
    // Top = the module defined in the .v file.
    ASSERT_EQ(unit.top_module_name, "mixed_sub");
    EXPECT_EQ(unit.modules.at("mixed_sub").lang, HdlLang::Verilog);
}
