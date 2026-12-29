// UVM & IEEE 1800-2017 Conformance Expansion Tests
// Covers EventRegion ordering (§6.6), UVM extraction bridge (§1800.2), and SV Linter safety.

#include <gtest/gtest.h>
#include "core/ir.h"
#include "uvm/uvm_extractor.h"
#include "lint/sv_linter.h"

#include <filesystem>
#include <fstream>
#include <string>

using namespace devsil;

TEST(ConformanceTest, IeeeSchedulingRegionOrdering) {
    EXPECT_LT(static_cast<int>(ir::EventRegion::Preponed), static_cast<int>(ir::EventRegion::Active));
    EXPECT_LT(static_cast<int>(ir::EventRegion::Active), static_cast<int>(ir::EventRegion::NBA));
    EXPECT_LT(static_cast<int>(ir::EventRegion::NBA), static_cast<int>(ir::EventRegion::ReNBA));
    EXPECT_LT(static_cast<int>(ir::EventRegion::ReNBA), static_cast<int>(ir::EventRegion::Observed));
    EXPECT_LT(static_cast<int>(ir::EventRegion::Observed), static_cast<int>(ir::EventRegion::Postponed));
    EXPECT_LT(static_cast<int>(ir::EventRegion::Postponed), static_cast<int>(ir::EventRegion::PrePost));
    EXPECT_STREQ(ir::event_region_name(ir::EventRegion::NBA), "NBA");

    ir::Stmt stmt;
    EXPECT_EQ(stmt.region, ir::EventRegion::Active);
}

TEST(ConformanceTest, UvmExtractorHierarchyAndStimuli) {
    const std::string path = "/tmp/devsil_test_uvm_tb.sv";
    {
        std::ofstream out(path);
        out << "class axi_seq_item extends uvm_sequence_item;\n"
            << "  rand logic [7:0] addr;\n"
            << "  rand bit [3:0] len;\n"
            << "endclass\n"
            << "class axi_env extends uvm_env;\n"
            << "endclass\n"
            << "class axi_test extends uvm_test;\n"
            << "  // uvm_config_db#(int)::set(this, \"env.agent\", \"active\", 1);\n"
            << "endclass\n";
    }

    auto res = uvm::extract_uvm_from_file(path);
    ASSERT_TRUE(res.success) << res.error_message;
    EXPECT_EQ(res.top_test, "axi_test");
    EXPECT_EQ(res.components.size(), 3u);
    ASSERT_EQ(res.rand_fields.size(), 2u);
    EXPECT_EQ(res.rand_fields[0].field_name, "addr");
    EXPECT_EQ(res.rand_fields[0].bit_width, 8);

    auto stim_a = uvm::build_stimuli_from_uvm(res, 42);
    auto stim_b = uvm::build_stimuli_from_uvm(res, 42);
    ASSERT_EQ(stim_a.size(), 2u);
    EXPECT_EQ(stim_a[0].value, stim_b[0].value);
    EXPECT_LE(stim_a[0].value, 255u);

    std::filesystem::remove(path);
}

TEST(ConformanceTest, SvLinterPreviewApplyAndUndo) {
    const std::string path = "/tmp/devsil_test_lint.sv";
    const std::string original = "module bad_mod;\n  initial $random;\n";
    {
        std::ofstream out(path);
        out << original;
    }

    auto report = lint::lint_file(path);
    EXPECT_GE(report.diagnostics.size(), 2u);
    EXPECT_NE(report.to_json().find("SV1001"), std::string::npos);

    std::string diff = lint::preview_fixes(path);
    EXPECT_NE(diff.find("+endmodule"), std::string::npos);

    auto fix = lint::apply_fixes_with_backup(path, false);
    EXPECT_TRUE(fix.applied);
    EXPECT_EQ(fix.fixes_applied, 1);
    EXPECT_TRUE(std::filesystem::exists(fix.backup_path));

    auto after = lint::lint_file(path);
    bool has_sv1001 = false;
    for (const auto& d : after.diagnostics) {
        if (d.rule_id == "SV1001") has_sv1001 = true;
    }
    EXPECT_FALSE(has_sv1001);

    EXPECT_TRUE(lint::undo_last_fix(path));
    EXPECT_FALSE(std::filesystem::exists(fix.backup_path));

    std::ifstream in(path);
    std::string restored((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    EXPECT_EQ(restored, original);

    std::filesystem::remove(path);
}

TEST(ConformanceTest, AxiTestbenchExtractionAndLinting) {
    if (!std::filesystem::exists("AXI/AXI_TB/axi_test.sv")) {
        GTEST_SKIP() << "AXI/ testbench directory not present in workspace";
    }

    auto test_res = uvm::extract_uvm_from_file("AXI/AXI_TB/axi_test.sv");
    ASSERT_TRUE(test_res.success) << test_res.error_message;
    EXPECT_EQ(test_res.top_test, "axi_test");
    EXPECT_GE(test_res.components.size(), 2u);  // axi_test + test1
    EXPECT_FALSE(test_res.config_db_entries.empty());

    auto trans_res = uvm::extract_uvm_from_file("AXI/AXI_TB/axi_trans.sv");
    ASSERT_TRUE(trans_res.success) << trans_res.error_message;
    EXPECT_GE(trans_res.rand_fields.size(), 10u);  // AWID, AWADDR, WDATA[], etc.

    auto lint_if = lint::lint_file("AXI/AXI_IF/axi_if.sv");
    EXPECT_EQ(lint_if.file_path, "AXI/AXI_IF/axi_if.sv");
    auto lint_top = lint::lint_file("AXI/AXI_TOP/top.sv");
    EXPECT_EQ(lint_top.file_path, "AXI/AXI_TOP/top.sv");
}

TEST(ConformanceTest, OpenTitanStyleFilelistAndPackageCli) {
    ASSERT_TRUE(std::filesystem::exists("tests/specimens/opentitan_soc/opentitan.f"));
    if (!std::filesystem::exists("build/src/DevSil")) {
        GTEST_SKIP() << "build/src/DevSil not present in current build tree";
    }
    int rc = std::system(
        "./build/src/DevSil -f tests/specimens/opentitan_soc/opentitan.f --diag-format gcc > /tmp/devsil_ot_out.txt 2>&1");
    (void)rc;
    std::ifstream out("/tmp/devsil_ot_out.txt");
    std::string text((std::istreambuf_iterator<char>(out)), std::istreambuf_iterator<char>());
    std::filesystem::remove("/tmp/devsil_ot_out.txt");
    if (text.find("Frontend version: stub") != std::string::npos) {
        GTEST_SKIP() << "Stub frontend active (Slang not installed)";
    }
    EXPECT_NE(text.find("Top module: opentitan_top"), std::string::npos);
    EXPECT_NE(text.find("Build succeeded: 0 errors"), std::string::npos);
}

TEST(ConformanceTest, OpenTitanRvTimerPeripheralElab) {
    ASSERT_TRUE(std::filesystem::exists("tests/specimens/opentitan_soc/rv_timer.f"));
    if (!std::filesystem::exists("build/src/DevSil")) {
        GTEST_SKIP() << "build/src/DevSil not present in current build tree";
    }
    int rc = std::system(
        "./build/src/DevSil -f tests/specimens/opentitan_soc/rv_timer.f --diag-format gcc > /tmp/devsil_rvt_out.txt 2>&1");
    (void)rc;
    std::ifstream out("/tmp/devsil_rvt_out.txt");
    std::string text((std::istreambuf_iterator<char>(out)), std::istreambuf_iterator<char>());
    std::filesystem::remove("/tmp/devsil_rvt_out.txt");
    if (text.find("Frontend version: stub") != std::string::npos) {
        GTEST_SKIP() << "Stub frontend active (Slang not installed)";
    }
    EXPECT_NE(text.find("Top module: rv_timer_lite"), std::string::npos);
    EXPECT_NE(text.find("Build succeeded: 0 errors"), std::string::npos);
}
