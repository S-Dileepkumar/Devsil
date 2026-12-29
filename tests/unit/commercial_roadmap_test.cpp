// T-027..T-033 & AI-017..025 — Commercial Roadmap Verification Suite
// Covers SV OOP/vif/dyn-array/queue/mailbox/semaphore, constrained randomize(),
// UVM phase runner + config_db, static partitioning, multi-seed coverage merge,
// expanded linter rules, and AI platform routing/oracle validation.

#include <gtest/gtest.h>
#include "ai/ai_platform.h"
#include "lint/sv_linter.h"
#include "runtime/scale_coverage_gui.h"
#include "runtime/sv_oop_runtime.h"

#include <filesystem>
#include <fstream>
#include <string>
#include <unordered_map>

using namespace devsil;

TEST(CommercialRoadmapTest, SvOopInheritanceVirtualDispatchAndVif) {
    runtime::SvClassRegistry reg;
    reg.register_class("uvm_object");
    reg.register_class("axi_trans", "uvm_object");
    reg.register_virtual_method("uvm_object", "kind_id", [](runtime::SvObject&) { return 1ULL; });
    reg.register_virtual_method("axi_trans", "kind_id", [](runtime::SvObject& o) {
        uint64_t addr = 0;
        o.get_field("AWADDR", addr);
        return addr + 10;
    });

    EXPECT_TRUE(reg.is_derived_from("axi_trans", "uvm_object"));
    EXPECT_FALSE(reg.is_derived_from("uvm_object", "axi_trans"));

    auto obj = reg.create_object("axi_trans");
    ASSERT_NE(obj, nullptr);
    obj->set_field("AWADDR", 0x100);
    uint64_t res = 0;
    EXPECT_TRUE(reg.invoke_virtual(*obj, "kind_id", res));
    EXPECT_EQ(res, 0x10AULL);

    uint64_t awvalid = 0;
    runtime::SvVirtualInterface vif;
    vif.bind_signal("AWVALID", &awvalid);
    EXPECT_TRUE(vif.write("AWVALID", 1));
    uint64_t rd = 0;
    EXPECT_TRUE(vif.read("AWVALID", rd));
    EXPECT_EQ(rd, 1ULL);
}

TEST(CommercialRoadmapTest, DynamicContainersQueueMailboxSemaphore) {
    runtime::SvDynamicArray<uint32_t> wdata = {0x11, 0x22, 0x33};
    EXPECT_EQ(wdata.size(), 3u);

    runtime::SvQueue<int> q;
    q.push_back(2);
    q.push_front(1);
    int v = 0;
    ASSERT_TRUE(q.pop_front(v));
    EXPECT_EQ(v, 1);

    runtime::SvMailbox<int> mb(1);
    EXPECT_TRUE(mb.try_put(42));
    EXPECT_FALSE(mb.try_put(99));  // bounded full
    ASSERT_TRUE(mb.try_get(v));
    EXPECT_EQ(v, 42);

    runtime::SvSemaphore sem(2);
    EXPECT_TRUE(sem.try_get(2));
    EXPECT_FALSE(sem.try_get(1));
    sem.put(1);
    EXPECT_EQ(sem.available(), 1);
}

TEST(CommercialRoadmapTest, AxiConstrainedRandomize) {
    runtime::SvConstraintSolver solver(1337);
    solver.add_var({"AWID", 4, 0, 15, {}, "", "", 0, "", 0});
    solver.add_var({"WID", 4, 0, 15, {}, "AWID", "", 0, "", 0});
    solver.add_var({"AWSIZE", 3, 0, 7, {0, 1, 2}, "", "", 0, "", 0});
    solver.add_var({"AWBURST", 2, 0, 2, {0, 1, 2}, "", "", 0, "", 0});
    solver.add_var({"AWLEN", 4, 0, 15, {}, "", "", 0, "", 0});
    solver.add_var({"WDATA_size", 5, 1, 16, {}, "", "AWLEN", 1, "", 0});
    solver.solve_before("AWID", "WID");
    solver.solve_before("AWLEN", "WDATA_size");

    std::unordered_map<std::string, uint64_t> out;
    ASSERT_TRUE(solver.randomize(out));
    EXPECT_EQ(out["AWID"], out["WID"]);
    EXPECT_LE(out["AWSIZE"], 2ULL);
    EXPECT_NE(out["AWBURST"], 3ULL);
    EXPECT_EQ(out["WDATA_size"], out["AWLEN"] + 1ULL);
}

TEST(CommercialRoadmapTest, UvmPhaseRunnerAndConfigDb) {
    runtime::UvmPhaseRunner runner;
    runner.config_db().set("*", "no_of_masters", 2);

    int phases_seen = 0;
    uint64_t cfg_val = 0;
    runner.register_component("axi_test", [&](runtime::UvmPhaseKind ph, runtime::UvmConfigDb& db) {
        ++phases_seen;
        if (ph == runtime::UvmPhaseKind::Build) {
            EXPECT_TRUE(db.get("axi_test", "no_of_masters", cfg_val));
        }
    });

    auto executed = runner.run_test("axi_test");
    EXPECT_EQ(executed.size(), 6u);
    EXPECT_EQ(phases_seen, 6);
    EXPECT_EQ(cfg_val, 2ULL);
    EXPECT_EQ(runner.active_test(), "axi_test");
}

TEST(CommercialRoadmapTest, ScalePartitioningAndParamHash) {
    auto parts = runtime::StaticPartitioner::partition({"p0", "p1", "p2", "p3", "p4"}, 2);
    ASSERT_EQ(parts.size(), 2u);
    EXPECT_EQ(parts[0].size(), 3u);
    EXPECT_EQ(parts[1].size(), 2u);

    uint64_t h1 = runtime::StaticPartitioner::param_signature_hash({{"W", "32"}, {"N", "4"}});
    uint64_t h2 = runtime::StaticPartitioner::param_signature_hash({{"N", "4"}, {"W", "32"}});
    uint64_t h3 = runtime::StaticPartitioner::param_signature_hash({{"N", "8"}, {"W", "32"}});
    EXPECT_EQ(h1, h2);
    EXPECT_NE(h1, h3);
}

TEST(CommercialRoadmapTest, CoverageMergeAndExpandedLinter) {
    runtime::MergedCoverageDb db1;
    db1.line_hits["a.sv:1"] = 1;
    db1.line_hits["a.sv:2"] = 0;
    runtime::MergedCoverageDb db2;
    db2.line_hits["a.sv:2"] = 3;
    db2.toggle_hits["clk:0"] = 10;

    db1.merge_from(db2);
    EXPECT_DOUBLE_EQ(db1.line_coverage_pct(), 100.0);
    EXPECT_NE(db1.to_json().find("\"line_coverage_pct\":100"), std::string::npos);
    EXPECT_NE(db1.to_html().find("100%"), std::string::npos);

    const std::string sv = "/tmp/devsil_lint_extra.sv";
    {
        std::ofstream out(sv);
        out << "module m;\n"
            << "  always_ff @(posedge clk) q = d;\n"
            << "  always_comb y <= a;\n"
            << "  always_latch if (en) l = d;\n"
            << "  always @* z = a;\n"
            << "  always @(posedge clk) r <= d;\n"
            << "  casex (sel) 1'bx: z = 1; endcase\n"
            << "endmodule\n";
    }
    auto rep = lint::lint_file(sv);
    std::filesystem::remove(sv);
    bool saw_5001 = false, saw_5002 = false, saw_6001 = false, saw_6002 = false;
    bool saw_7001 = false, saw_7002 = false;
    for (const auto& d : rep.diagnostics) {
        if (d.rule_id == "SV5001") saw_5001 = true;
        if (d.rule_id == "SV5002") saw_5002 = true;
        if (d.rule_id == "SV6001") saw_6001 = true;
        if (d.rule_id == "SV6002") saw_6002 = true;
        if (d.rule_id == "SV7001") saw_7001 = true;
        if (d.rule_id == "SV7002") saw_7002 = true;
    }
    EXPECT_TRUE(saw_5001);
    EXPECT_TRUE(saw_5002);
    EXPECT_TRUE(saw_6001);
    EXPECT_TRUE(saw_6002);
    EXPECT_TRUE(saw_7001);
    EXPECT_TRUE(saw_7002);
}

TEST(CommercialRoadmapTest, AiPlatformRouterAndSimOracle) {
    ai::AiPlatformRouter router;
    router.register_provider({"ollama-local", "http://localhost:11434", false, true});
    router.set_budget({8192, 8192, false});
    EXPECT_EQ(router.route_model(ai::TaskComplexity::Simple), "local-small");
    EXPECT_EQ(router.route_model(ai::TaskComplexity::Medium), "local-coder-7b");
    EXPECT_EQ(router.route_model(ai::TaskComplexity::Complex), "hybrid-frontier");
    EXPECT_TRUE(router.can_load_model(4096));
    EXPECT_FALSE(router.can_load_model(16384));

    ai::SimOracleValidation ok{"dut.sv", true, true, 0};
    ai::SimOracleValidation bad{"dut.sv", true, false, 1};
    EXPECT_TRUE(ok.accepted());
    EXPECT_FALSE(bad.accepted());
}
