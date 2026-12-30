// T-026 — Live DPI-C Active-Region Queue & Observed-Region SVA Runtime Tests

#include <gtest/gtest.h>
#include "core/ir.h"
#include "runtime/dpi_runtime.h"
#include "runtime/engine.h"

#include <memory>

using namespace devsil;

namespace {

int g_dpi_active_hits = 0;
void dpi_active_cb() { ++g_dpi_active_hits; }

ir::Expr make_const(uint64_t val, int width = 1) {
    ir::Expr e;
    e.kind = ir::ExprKind::Const;
    e.width = width;
    e.const_val = val;
    return e;
}

ir::Stmt make_assert_stmt(std::string label, uint64_t cond_val) {
    ir::Stmt s;
    s.kind = ir::StmtKind::Assert;
    s.target = std::move(label);
    s.cond = std::make_unique<ir::Expr>(make_const(cond_val));
    return s;
}

ir::Stmt make_cover_stmt(std::string label, uint64_t cond_val) {
    ir::Stmt s;
    s.kind = ir::StmtKind::Cover;
    s.target = std::move(label);
    s.cond = std::make_unique<ir::Expr>(make_const(cond_val));
    return s;
}

ir::CompileUnit make_unit_with_stmt(ir::Stmt stmt) {
    ir::IRModule mod;
    mod.name = "sva_top";
    mod.signals = {{"dummy", ir::DataType::Logic, 1, "", false}};

    ir::ProceduralBlock init;
    init.type = ir::BlockType::Initial;
    init.body_ir = "sva_init";
    init.body.push_back(std::make_unique<ir::Stmt>(std::move(stmt)));
    mod.procedural_blocks.push_back(std::move(init));

    ir::CompileUnit unit;
    unit.top_module_name = "sva_top";
    unit.modules.emplace("sva_top", std::move(mod));
    return unit;
}

}  // namespace

TEST(DpiSvaRuntimeTest, ActiveRegionFlushesQueuedDpiCalls) {
    g_dpi_active_hits = 0;
    runtime::schedule_imported_function(&dpi_active_cb, 5);
    ASSERT_EQ(runtime::pending_dpi_calls(), 1u);

    auto unit = make_unit_with_stmt(make_cover_stmt("cov_ok", 1));
    auto sim = runtime::create_native_simulator();
    sim->initialize(unit, "sva_top");

    runtime::SimConfig cfg;
    cfg.top_module = "sva_top";
    cfg.sim_duration_ns = 10;
    auto res = sim->run(cfg);

    EXPECT_EQ(res.status, runtime::SimResult::Status::Pass);
    EXPECT_EQ(runtime::pending_dpi_calls(), 0u);
    EXPECT_EQ(g_dpi_active_hits, 1);
}

TEST(DpiSvaRuntimeTest, ObservedRegionAssertFailAndPass) {
    {
        auto unit = make_unit_with_stmt(make_assert_stmt("chk_fail", 0));
        auto sim = runtime::create_native_simulator();
        sim->initialize(unit, "sva_top");

        runtime::SimConfig cfg;
        cfg.top_module = "sva_top";
        cfg.sim_duration_ns = 10;
        auto res = sim->run(cfg);

        EXPECT_EQ(res.status, runtime::SimResult::Status::Fail);
        ASSERT_FALSE(res.diagnostics.empty());
        EXPECT_EQ(res.diagnostics.front().code, "DSV-5001");
        EXPECT_EQ(res.diagnostics.front().ieee_clause, 16u);
    }

    {
        auto unit = make_unit_with_stmt(make_assert_stmt("chk_pass", 1));
        auto sim = runtime::create_native_simulator();
        sim->initialize(unit, "sva_top");

        runtime::SimConfig cfg;
        cfg.top_module = "sva_top";
        cfg.sim_duration_ns = 10;
        auto res = sim->run(cfg);

        EXPECT_EQ(res.status, runtime::SimResult::Status::Pass);
        EXPECT_TRUE(res.diagnostics.empty());
    }
}

TEST(DpiSvaRuntimeTest, NoAssertAndNoStopFailAndBranchCoverage) {
    // --no-assert skips Observed-region assertion failure completely
    {
        auto unit = make_unit_with_stmt(make_assert_stmt("chk_disabled", 0));
        auto sim = runtime::create_native_simulator();
        sim->initialize(unit, "sva_top");

        runtime::SimConfig cfg;
        cfg.top_module = "sva_top";
        cfg.sim_duration_ns = 10;
        cfg.enable_assert = false;
        auto res = sim->run(cfg);

        EXPECT_EQ(res.status, runtime::SimResult::Status::Pass);
        EXPECT_TRUE(res.diagnostics.empty());
    }

    // --no-stop-fail downgrades DSV-5001 to Warning and keeps status Pass
    {
        auto unit = make_unit_with_stmt(make_assert_stmt("chk_warn", 0));
        auto sim = runtime::create_native_simulator();
        sim->initialize(unit, "sva_top");

        runtime::SimConfig cfg;
        cfg.top_module = "sva_top";
        cfg.sim_duration_ns = 10;
        cfg.no_stop_fail = true;
        auto res = sim->run(cfg);

        EXPECT_EQ(res.status, runtime::SimResult::Status::Pass);
        ASSERT_EQ(res.diagnostics.size(), 1u);
        EXPECT_EQ(res.diagnostics.front().code, "DSV-5001");
        EXPECT_EQ(res.diagnostics.front().severity, ir::Diagnostic::Severity::Warning);
    }

    // --coverage-branch tracks real taken/not-taken arms on StmtKind::If
    {
        ir::Stmt br;
        br.kind = ir::StmtKind::If;
        br.cond = std::make_unique<ir::Expr>(make_const(1));
        br.then_stmt = std::make_unique<ir::Stmt>(make_cover_stmt("taken", 1));

        auto unit = make_unit_with_stmt(std::move(br));
        auto sim = runtime::create_native_simulator();
        sim->initialize(unit, "sva_top");

        runtime::SimConfig cfg;
        cfg.top_module = "sva_top";
        cfg.sim_duration_ns = 10;
        cfg.coverage_enabled = true;
        cfg.coverage_branch = true;
        auto res = sim->run(cfg);

        EXPECT_EQ(res.status, runtime::SimResult::Status::Pass);
        EXPECT_DOUBLE_EQ(res.coverage.branch_coverage_pct, 50.0);
    }
}
