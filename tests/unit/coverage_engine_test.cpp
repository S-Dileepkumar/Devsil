// T-011 Phase 2 — GTest for CoverageDatabase counters + SQLite write (VER-007).
// Exercises record_hit/record_toggle/record_assertion + write_db + LRU (INF-005).

#include "../src/runtime/coverage.h"
#include "../src/core/ir.h"
#include <gtest/gtest.h>
#include <filesystem>
#include <string>
#include "sqlite3.h"

using devsil::runtime::CoverageConfig;
using devsil::runtime::CoverageDatabase;

namespace {
std::string tmp_db(const char* name) {
    std::string p = (std::filesystem::temp_directory_path() / name).string();
    std::error_code ec;
    std::filesystem::remove(p, ec);
    return p;
}

int query_int(sqlite3* db, const std::string& sql, int def = 0) {
    sqlite3_stmt* st = nullptr;
    if (sqlite3_prepare_v2(db, sql.c_str(), -1, &st, nullptr) != SQLITE_OK) return def;
    int v = def;
    if (sqlite3_step(st) == SQLITE_ROW) v = sqlite3_column_int(st, 0);
    sqlite3_finalize(st);
    return v;
}
}  // namespace

TEST(CoverageEngineTest, DisabledDbIsNoOp) {
    CoverageConfig cfg;
    cfg.enabled = false;
    CoverageDatabase db(cfg);
    db.record_hit(1);
    EXPECT_EQ(db.line_hits_count(), 0u);
    EXPECT_TRUE(db.write_db());  // disabled write is a no-op success
}

TEST(CoverageEngineTest, BasicWriteProducesTablesAndHits) {
    CoverageConfig cfg;
    cfg.enabled = true;
    cfg.output_path = tmp_db("cov_basic.db");
    CoverageDatabase db(cfg);

    db.record_hit(1);
    db.record_hit(1);
    db.record_hit(2);
    db.record_toggle(100, 0);
    db.record_toggle(100, 1);
    db.record_assertion({"test.sv", 10, 0}, true);
    db.record_assertion({"test.sv", 10, 0}, false);
    db.record_assertion({"test.sv", 20, 0}, true);

    // Attribute line_hits to a real file:line (engine provides this from IR).
    db.set_location_map({{1, {"f.sv", 5, 0}}, {2, {"f.sv", 9, 0}}});

    ASSERT_TRUE(db.write_db());

    sqlite3* conn = nullptr;
    ASSERT_EQ(sqlite3_open(cfg.output_path.c_str(), &conn), SQLITE_OK);
    EXPECT_EQ(query_int(conn, "SELECT COUNT(*) FROM coverage_file"), 2);
    // line_hits: two statements, hits 2 and 1
    EXPECT_EQ(query_int(conn, "SELECT hits FROM line_hits WHERE line=5"), 2);
    EXPECT_EQ(query_int(conn, "SELECT hits FROM line_hits WHERE line=9"), 1);
    // bit_toggles: signal_id=100, bits 0 and 1
    EXPECT_EQ(query_int(conn,
        "SELECT toggles FROM bit_toggles WHERE signal_id=100 AND bit=0"), 1);
    EXPECT_EQ(query_int(conn,
        "SELECT toggles FROM bit_toggles WHERE signal_id=100 AND bit=1"), 1);
    // assertion_hits: test.sv:10 has 2 hits (1 pass, 1 fail); test.sv:20 = 1 pass
    EXPECT_EQ(query_int(conn,
        "SELECT hits FROM assertion_hits WHERE line=10"), 2);
    EXPECT_EQ(query_int(conn,
        "SELECT pass FROM assertion_hits WHERE line=10"), 1);
    EXPECT_EQ(query_int(conn,
        "SELECT fail FROM assertion_hits WHERE line=10"), 1);
    EXPECT_EQ(query_int(conn,
        "SELECT pass FROM assertion_hits WHERE line=20"), 1);
    sqlite3_close(conn);
    std::error_code ec;
    std::filesystem::remove(cfg.output_path, ec);
}

TEST(CoverageEngineTest, ReusingDatabaseReplacesPreviousRunData) {
    const std::string path = tmp_db("cov_replace_run.db");
    CoverageConfig cfg;
    cfg.enabled = true;
    cfg.output_path = path;
    {
        CoverageDatabase first_run(cfg);
        first_run.record_hit(1);
        first_run.record_hit(1);
        first_run.record_hit(2);
        first_run.record_toggle(100, 0);
        first_run.record_assertion({"first.sv", 10, 0}, true);
        first_run.set_location_map(
            {{1, {"first.sv", 5, 0}}, {2, {"old.sv", 9, 0}}});
        ASSERT_TRUE(first_run.write_db());
    }
    {
        CoverageDatabase second_run(cfg);
        second_run.record_hit(1);
        second_run.set_location_map({{1, {"second.sv", 3, 0}}});
        ASSERT_TRUE(second_run.write_db());
    }

    sqlite3* conn = nullptr;
    ASSERT_EQ(sqlite3_open_v2(path.c_str(), &conn, SQLITE_OPEN_READONLY, nullptr), SQLITE_OK);
    EXPECT_EQ(query_int(conn, "SELECT COUNT(*) FROM coverage_file"), 1);
    EXPECT_EQ(query_int(conn, "SELECT hits FROM line_hits WHERE line=3"), 1);
    EXPECT_EQ(query_int(conn, "SELECT COUNT(*) FROM bit_toggles"), 0);
    EXPECT_EQ(query_int(conn, "SELECT COUNT(*) FROM assertion_hits"), 0);
    sqlite3_close(conn);
    std::error_code ec;
    std::filesystem::remove(path, ec);
}

TEST(CoverageEngineTest, LruEvictionBoundsLineHits) {
    CoverageConfig cfg;
    cfg.enabled = true;
    cfg.max_memory_bytes = 4 * 64;  // hold only ~4 entries
    cfg.output_path = tmp_db("cov_lru.db");
    CoverageDatabase db(cfg);

    for (uint64_t i = 1; i <= 100; ++i) db.record_hit(i);
    // 100 distinct ids; cap ~4 -> most evicted, newest kept
    EXPECT_LE(db.line_hits_count(), 4u);

    ASSERT_TRUE(db.write_db());
    sqlite3* conn = nullptr;
    ASSERT_EQ(sqlite3_open(cfg.output_path.c_str(), &conn), SQLITE_OK);
    // line_hits has no coverage_id column (only file/line), but the count of
    // rows written reflects surviving entries — bounded by the LRU cap.
    EXPECT_LE(query_int(conn, "SELECT COUNT(*) FROM line_hits"), 4);
    sqlite3_close(conn);
    std::error_code ec;
    std::filesystem::remove(cfg.output_path, ec);
}

TEST(CoverageEngineTest, MemoryPressureTriggersEviction) {
    CoverageConfig cfg;
    cfg.enabled = true;
    cfg.max_memory_bytes = 2 * 64;
    CoverageDatabase db(cfg);
    for (uint64_t i = 1; i <= 50; ++i) db.record_hit(i);
    db.set_memory_pressure(1024);
    EXPECT_LE(db.line_hits_count(), 2u);
}
