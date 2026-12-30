// T-011 Phase 4 — end-to-end coverage through the engine with real events:
// hand-built IR (initial + always_ff posedge counter), coverage on, DB written
// at end-of-run, CLI report reads it back. Complements coverage_ir_test (IR
// only) and coverage_engine_test (DB counters only).
//
// Called by: ctest CoverageIntegration_TESTS

#include "../src/runtime/engine.h"
#include "../src/runtime/waveform.h"
#include "../src/core/ir.h"
#include "../src/cli/coverage_report.h"
#include "sqlite3.h"
#include <gtest/gtest.h>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

namespace devsil {
namespace runtime {

// IR helpers (mirrors tests/unit/native_engine_test.cpp style)
namespace {

std::unique_ptr<ir::Expr> mk_const(uint64_t v, int w = 1) {
    auto e = std::make_unique<ir::Expr>();
    e->kind = ir::ExprKind::Const;
    e->width = w;
    e->const_val = v;
    return e;
}

std::unique_ptr<ir::Expr> mk_var(const std::string& n, int w = 1) {
    auto e = std::make_unique<ir::Expr>();
    e->kind = ir::ExprKind::VarRef;
    e->width = w;
    e->name = n;
    return e;
}

std::unique_ptr<ir::Expr> mk_bin(char op, std::unique_ptr<ir::Expr> l,
                                 std::unique_ptr<ir::Expr> r, int w) {
    auto e = std::make_unique<ir::Expr>();
    e->kind = ir::ExprKind::Binary;
    e->width = w;
    e->op = op;
    e->lhs = std::move(l);
    e->rhs = std::move(r);
    return e;
}

std::unique_ptr<ir::Stmt> mk_assign(const std::string& t,
                                    std::unique_ptr<ir::Expr> v) {
    auto s = std::make_unique<ir::Stmt>();
    s->kind = ir::StmtKind::Assign;
    s->target = t;
    s->value = std::move(v);
    return s;
}

std::unique_ptr<ir::Stmt> mk_nba(const std::string& t,
                                 std::unique_ptr<ir::Expr> v) {
    auto s = std::make_unique<ir::Stmt>();
    s->kind = ir::StmtKind::NBA;
    s->target = t;
    s->value = std::move(v);
    return s;
}

std::unique_ptr<ir::Stmt> mk_if(std::unique_ptr<ir::Expr> cond,
                                std::unique_ptr<ir::Stmt> then_stmt) {
    auto s = std::make_unique<ir::Stmt>();
    s->kind = ir::StmtKind::If;
    s->cond = std::move(cond);
    s->then_stmt = std::move(then_stmt);
    return s;
}

template <typename... Args>
std::vector<std::unique_ptr<ir::Stmt>> stmts(Args&&... a) {
    std::vector<std::unique_ptr<ir::Stmt>> v;
    v.reserve(sizeof...(a));
    (v.emplace_back(std::move(a)), ...);
    return v;
}

int db_int(const std::string& path, const char* sql, int def = 0) {
    sqlite3* db = nullptr;
    if (sqlite3_open_v2(path.c_str(), &db, SQLITE_OPEN_READONLY, nullptr)
        != SQLITE_OK) {
        if (db) sqlite3_close(db);
        return def;
    }
    sqlite3_stmt* st = nullptr;
    int v = def;
    if (sqlite3_prepare_v2(db, sql, -1, &st, nullptr) == SQLITE_OK) {
        if (sqlite3_step(st) == SQLITE_ROW) v = sqlite3_column_int(st, 0);
        sqlite3_finalize(st);
    }
    sqlite3_close(db);
    return v;
}

}  // namespace

TEST(CoverageIntegrationTest, EndToEndRunWritesDbAndReport) {
    const auto temp_dir = std::filesystem::temp_directory_path();
    const std::string source_path = (temp_dir / "cov_e2e.sv").string();
    {
        std::ofstream source(source_path);
        ASSERT_TRUE(source.is_open());
        source << "module top;\n"
               << "  logic clk;\n"
               << "  <unsafe>& source;\n"
               << "  logic [3:0] count;\n"
               << "  initial begin\n"
               << "    clk = 0;\n"
               << "  end\n"
               << "endmodule\n";
    }

    ir::CompileUnit unit;
    unit.top_module_name = "top";
    auto& mod = unit.modules.emplace("top", ir::IRModule()).first->second;
    mod.name = "top";
    mod.signals = {{"clk", ir::DataType::Logic, 1, "", false},
                   {"count", ir::DataType::Logic, 4, "", false}};

    // initial: clk=0, count=0, clk=1 (one posedge at t=0)
    ir::ProceduralBlock init;
    init.type = ir::BlockType::Initial;
    init.body_ir = "init";
    init.loc = {source_path, 3, 0};
    init.body = stmts(
        mk_assign("top.clk", mk_const(0, 1)),
        mk_assign("top.count", mk_const(0, 4)),
        mk_assign("top.clk", mk_const(1, 1)));
    mod.procedural_blocks.push_back(std::move(init));

    // always_ff @(posedge clk) count <= count + 1
    ir::ProceduralBlock ff;
    ff.type = ir::BlockType::AlwaysFF;
    ff.sensitivity_list = {"posedge clk"};
    ff.body_ir = "ff";
    ff.loc = {source_path, 8, 0};
    ff.body = stmts(mk_if(mk_const(1), mk_nba("top.count",
        mk_bin('+', mk_var("top.count", 4), mk_const(1, 4), 4))));
    mod.procedural_blocks.push_back(std::move(ff));

    const std::string db_path = (temp_dir / "cov_e2e.db").string();
    const std::string html_path = (temp_dir / "cov_e2e.html").string();
    std::error_code ec;
    std::filesystem::remove(db_path, ec);

    auto sim = create_native_simulator(nullptr);
    ASSERT_NE(sim, nullptr);
    sim->initialize(unit, "top");  // assigns coverage ids + captures loc map

    SimConfig cfg;
    cfg.top_module = "top";
    cfg.sim_duration_ns = 10;
    cfg.coverage_enabled = true;
    cfg.coverage_output = db_path;
    cfg.coverage_branch = true;

    SimResult result = sim->run(cfg);
    EXPECT_EQ(result.status, SimResult::Status::Pass);
    ASSERT_TRUE(std::filesystem::exists(db_path)) << "coverage DB written";

    // Per-(file,line) aggregation: 3 init assigns share line 3. The if and
    // nested NBA share line 8. The constant true condition covers one arm.
    EXPECT_EQ(db_int(db_path, "SELECT COUNT(*) FROM line_hits"), 2);
    EXPECT_EQ(db_int(db_path,
        "SELECT hits FROM line_hits WHERE line=3"), 3);
    EXPECT_EQ(db_int(db_path,
        "SELECT hits FROM line_hits WHERE line=8"), 2);
    EXPECT_EQ(db_int(db_path,
        "SELECT true_hits FROM branch_hits"), 1);
    EXPECT_EQ(db_int(db_path,
        "SELECT false_hits FROM branch_hits"), 0);
    EXPECT_EQ(result.coverage.branch_arms_hit, 1u);
    EXPECT_EQ(result.coverage.branch_arms_total, 2u);
    EXPECT_DOUBLE_EQ(result.coverage.branch_coverage_pct, 50.0);
    // clk 0->1 flips bit 0; count 0->1 flips bit 0 -> toggles recorded.
    EXPECT_EQ(db_int(db_path, "SELECT SUM(toggles) FROM bit_toggles"), 2);

    // CLI report reads the DB the engine wrote.
    const auto rep = devsil::cli::read_coverage_db(db_path);
    EXPECT_TRUE(rep.db_openable);
    EXPECT_GT(rep.covered_lines, 0);
    ASSERT_EQ(rep.branches.size(), 1u);
    EXPECT_EQ(rep.branches.front().true_hits, 1u);
    EXPECT_EQ(rep.branches.front().false_hits, 0u);
    const std::string text = devsil::cli::format_report(rep, db_path);
    EXPECT_NE(text.find("Line Coverage"), std::string::npos);
    EXPECT_NE(text.find("locations covered"), std::string::npos);

    ASSERT_TRUE(devsil::cli::write_html_report(
        rep, db_path, html_path, "test-version", true,
        result.coverage.branch_arms_hit, result.coverage.branch_arms_total));
    std::ifstream html_file(html_path);
    ASSERT_TRUE(html_file.is_open());
    const std::string html((std::istreambuf_iterator<char>(html_file)),
                           std::istreambuf_iterator<char>());
    EXPECT_NE(html.find("test-version"), std::string::npos);
    EXPECT_NE(html.find("cov_e2e.sv"), std::string::npos);
    EXPECT_NE(html.find("&lt;unsafe&gt;&amp;"), std::string::npos);
    EXPECT_NE(html.find("Decision ID"), std::string::npos);
    EXPECT_NE(html.find("Not collected"), std::string::npos);
    EXPECT_NE(html.find("window.print()"), std::string::npos);
    EXPECT_NE(html.find("coverage-search"), std::string::npos);

    std::filesystem::remove(db_path, ec);
    std::filesystem::remove(html_path, ec);
    std::filesystem::remove(source_path, ec);
}

TEST(CoverageIntegrationTest, DisabledCoverageWritesNothing) {
    ir::CompileUnit unit;
    unit.top_module_name = "top";
    auto& mod = unit.modules.emplace("top", ir::IRModule()).first->second;
    mod.name = "top";
    mod.signals = {{"a", ir::DataType::Logic, 1, "", false}};
    ir::ProceduralBlock init;
    init.type = ir::BlockType::Initial;
    init.body_ir = "init";
    init.body = stmts(mk_assign("top.a", mk_const(1, 1)));
    mod.procedural_blocks.push_back(std::move(init));

    const std::string db_path =
        (std::filesystem::temp_directory_path() / "cov_disabled.db").string();
    std::error_code ec;
    std::filesystem::remove(db_path, ec);

    auto sim = create_native_simulator(nullptr);
    sim->initialize(unit, "top");
    SimConfig cfg;
    cfg.top_module = "top";
    cfg.sim_duration_ns = 5;
    cfg.coverage_enabled = false;
    cfg.coverage_output = db_path;
    (void)sim->run(cfg);

    EXPECT_FALSE(std::filesystem::exists(db_path))
        << "no DB when coverage disabled";
}

TEST(CoverageIntegrationTest, RejectsDatabaseWithoutCoverageSchema) {
    const std::string db_path =
        (std::filesystem::temp_directory_path() / "cov_invalid_schema.db").string();
    std::error_code ec;
    std::filesystem::remove(db_path, ec);
    sqlite3* db = nullptr;
    ASSERT_EQ(sqlite3_open(db_path.c_str(), &db), SQLITE_OK);
    ASSERT_EQ(sqlite3_close(db), SQLITE_OK);

    const auto report = devsil::cli::read_coverage_db(db_path);
    EXPECT_FALSE(report.db_openable);
    EXPECT_FALSE(report.error_message.empty());
    std::filesystem::remove(db_path, ec);
}

}  // namespace runtime
}  // namespace devsil
