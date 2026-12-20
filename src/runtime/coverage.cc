// T-011 — All-in-One Coverage (VER-007, INF-005).
// In-memory counters during simulation; single batched SQLite write at
// end-of-run (zero DB cost in the hot loop). LRU eviction bounds the
// line-hit table when the memory cap (INF-005) is exceeded.
//
// Called by: src/runtime/native_engine.cc (record_hit/toggle + write_db)
// Reads:  Stmt::coverage_id + ir::SourceLocation via set_location_map
// Writes: SQLite DB (coverage_file, line_hits, bit_toggles, assertion_hits)

#include "coverage.h"
#include "sqlite3.h"

#include <cstring>
#include <iostream>

namespace devsil {
namespace runtime {

namespace {
// Rough per-entry memory estimates for the INF-005 LRU cap (INF-005:
// "cache size capped at CACHE_MAX_BYTES, oldest entries evicted").
// These are estimates (unordered_map node size varies by allocator); fudge
// factor included so the cap is not exceeded in practice.
constexpr size_t kLineHitEntryBytes = 72;   // unordered_map node + LineHit
constexpr size_t kBitToggleEntryBytes = 40;  // unordered_map node + BitToggle
constexpr size_t kAssertEntryBytes = 112;    // string key + AssertHit
}  // namespace

CoverageDatabase::CoverageDatabase(CoverageConfig cfg) : config_(std::move(cfg)) {}
CoverageDatabase::~CoverageDatabase() = default;

void CoverageDatabase::record_hit(uint64_t coverage_id) {
    if (!config_.enabled || coverage_id == 0) return;
    line_hits_[coverage_id].hits++;

    // LRU: move to front (most-recently-used).
    auto it = lru_pos_.find(coverage_id);
    if (it == lru_pos_.end()) {
        lru_list_.push_front(coverage_id);
        lru_pos_[coverage_id] = lru_list_.begin();
    } else {
        lru_list_.erase(it->second);
        lru_list_.push_front(coverage_id);
        it->second = lru_list_.begin();
    }
    maybe_evict_lru();
}

void CoverageDatabase::record_toggle(uint64_t signal_hash, int bit_index) {
    if (!config_.enabled) return;
    // Bit index must fit in 6 bits (0..63) for the packed key. Width > 64
    // is not supported in the MVP; log once per run and ignore.
    if (bit_index < 0 || bit_index >= 64) {
        static bool warned = false;
        if (!warned) {
            std::cerr << "coverage: record_toggle bit_index " << bit_index
                      << " out of [0,63] range; ignoring (MVP supports widths <= 64)\n";
            warned = true;
        }
        return;
    }
    // Pack (hash, bit) into one key; bit fits in 6 bits.
    uint64_t key = (signal_hash << 6) | static_cast<uint64_t>(bit_index & 0x3F);
    bit_toggles_[key].toggles++;
}

void CoverageDatabase::record_assertion(const ir::SourceLocation& loc, bool pass) {
    if (!config_.enabled) return;
    auto& a = assertions_[assertion_key(loc)];
    if (pass) a.pass++; else a.fail++;
}

std::string CoverageDatabase::assertion_key(const ir::SourceLocation& loc) {
    return loc.file + ":" + std::to_string(loc.line);
}

void CoverageDatabase::maybe_evict_lru() {
    if (!config_.enabled) return;
    size_t est = line_hits_.size() * kLineHitEntryBytes
               + bit_toggles_.size() * kBitToggleEntryBytes
               + assertions_.size() * kAssertEntryBytes;
    while (est > config_.max_memory_bytes && !lru_list_.empty()) {
        uint64_t victim = lru_list_.back();
        lru_list_.pop_back();
        lru_pos_.erase(victim);
        line_hits_.erase(victim);
        est -= kLineHitEntryBytes;
    }
}

void CoverageDatabase::set_memory_pressure(size_t estimated_bytes) {
    if (estimated_bytes > config_.max_memory_bytes) maybe_evict_lru();
}

void CoverageDatabase::set_location_map(
    std::unordered_map<uint64_t, ir::SourceLocation> loc_map) {
    loc_map_ = std::move(loc_map);
}

bool CoverageDatabase::write_db() {
    if (!config_.enabled) return true;  // disabled: no-op, not an error
    const std::string path =
        config_.output_path.empty() ? "coverage.db" : config_.output_path;

    sqlite3* db = nullptr;
    const int rc = sqlite3_open_v2(path.c_str(), &db,
        SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, nullptr);
    if (rc != SQLITE_OK || db == nullptr) {
        if (db) sqlite3_close(db);
        std::cerr << "coverage: failed to open SQLite database '"
                  << path << "': " << sqlite3_errstr(rc) << "\n";
        return false;
    }

    // End-of-run, single-writer, no need to survive crash: fastest journal.
    (void)sqlite3_exec(db,
        "PRAGMA journal_mode=OFF; PRAGMA synchronous=OFF; BEGIN TRANSACTION;",
        nullptr, nullptr, nullptr);

    const char* schema =
        "CREATE TABLE IF NOT EXISTS coverage_file ("
        "  id INTEGER PRIMARY KEY AUTOINCREMENT,"
        "  path TEXT UNIQUE NOT NULL); "
        "CREATE TABLE IF NOT EXISTS line_hits ("
        "  file_id INTEGER NOT NULL,"
        "  line INTEGER NOT NULL,"
        "  hits INTEGER NOT NULL DEFAULT 0,"
        "  PRIMARY KEY(file_id, line),"
        "  FOREIGN KEY(file_id) REFERENCES coverage_file(id)); "
        "CREATE TABLE IF NOT EXISTS bit_toggles ("
        "  signal_id INTEGER NOT NULL,"
        "  bit INTEGER NOT NULL,"
        "  toggles INTEGER NOT NULL DEFAULT 0,"
        "  PRIMARY KEY(signal_id, bit)); "
        "CREATE TABLE IF NOT EXISTS assertion_hits ("
        "  file_id INTEGER NOT NULL,"
        "  line INTEGER NOT NULL,"
        "  hits INTEGER NOT NULL DEFAULT 0,"
        "  pass INTEGER NOT NULL DEFAULT 0,"
        "  fail INTEGER NOT NULL DEFAULT 0,"
        "  PRIMARY KEY(file_id, line),"
        "  FOREIGN KEY(file_id) REFERENCES coverage_file(id));";
    if (sqlite3_exec(db, schema, nullptr, nullptr, nullptr) != SQLITE_OK) {
        std::cerr << "coverage: schema creation failed: "
                  << sqlite3_errmsg(db) << "\n";
        sqlite3_close(db);
        return false;
    }

    // coverage_id -> (file, line), registered by the engine from the IR.
    auto file_id_of = [&](const char* path_cstr) -> int64_t {
        std::string p(path_cstr);
        int64_t fid = 0;
        sqlite3_stmt* stmt = nullptr;
        if (sqlite3_prepare_v2(db, "SELECT id FROM coverage_file WHERE path = ?",
                               -1, &stmt, nullptr) == SQLITE_OK) {
            sqlite3_bind_text(stmt, 1, p.c_str(), -1, SQLITE_TRANSIENT);
            if (sqlite3_step(stmt) == SQLITE_ROW) fid = sqlite3_column_int64(stmt, 0);
            sqlite3_finalize(stmt);
        }
        if (fid == 0) {
            stmt = nullptr;
            if (sqlite3_prepare_v2(db, "INSERT INTO coverage_file(path) VALUES(?)",
                                   -1, &stmt, nullptr) == SQLITE_OK) {
                sqlite3_bind_text(stmt, 1, p.c_str(), -1, SQLITE_TRANSIENT);
                sqlite3_step(stmt);
                sqlite3_finalize(stmt);
                fid = sqlite3_last_insert_rowid(db);
            }
        }
        return fid;
    };

    // line_hits: map coverage_id -> SourceLocation (from the engine).
    // UPSERT: several instrumented statements can share one source line;
    // aggregate hits per (file,line) row instead of losing the collision.
    for (const auto& [cov_id, hit] : line_hits_) {
        auto loc_it = loc_map_.find(cov_id);
        if (loc_it == loc_map_.end()) continue;  // evicted/unknown: skip
        const ir::SourceLocation& loc = loc_it->second;
        int64_t fid = file_id_of(loc.file.c_str());
        sqlite3_stmt* stmt = nullptr;
        if (sqlite3_prepare_v2(db,
                "INSERT INTO line_hits(file_id, line, hits) VALUES(?,?,?) "
                "ON CONFLICT(file_id, line) DO UPDATE SET hits = "
                "line_hits.hits + excluded.hits",
                -1, &stmt, nullptr) == SQLITE_OK) {
            sqlite3_bind_int64(stmt, 1, fid);
            sqlite3_bind_int(stmt, 2, static_cast<int>(loc.line));
            sqlite3_bind_int64(stmt, 3, static_cast<int64_t>(hit.hits));
            if (sqlite3_step(stmt) != SQLITE_DONE)
                std::cerr << "coverage: line_hits write failed: "
                          << sqlite3_errstr(sqlite3_errcode(db)) << "\n";
            sqlite3_finalize(stmt);
        }
    }

    // bit_toggles: decode packed key.
    for (const auto& [key, bt] : bit_toggles_) {
        uint64_t sig_id = key >> 6;
        int bit = static_cast<int>(key & 0x3F);
        sqlite3_stmt* stmt = nullptr;
        if (sqlite3_prepare_v2(db,
                "INSERT INTO bit_toggles(signal_id, bit, toggles) VALUES(?,?,?)",
                -1, &stmt, nullptr) == SQLITE_OK) {
            sqlite3_bind_int64(stmt, 1, static_cast<int64_t>(sig_id));
            sqlite3_bind_int(stmt, 2, bit);
            sqlite3_bind_int64(stmt, 3, static_cast<int64_t>(bt.toggles));
            sqlite3_step(stmt);
            sqlite3_finalize(stmt);
        }
    }

    // assertion_hits: key is "file:line".
    for (const auto& [key, ah] : assertions_) {
        size_t colon = key.rfind(':');
        if (colon == std::string::npos) continue;
        std::string file = key.substr(0, colon);
        int line = 0;
        try { line = std::stoi(key.substr(colon + 1)); } catch (...) { continue; }
        int64_t fid = file_id_of(file.c_str());
        sqlite3_stmt* stmt = nullptr;
        if (sqlite3_prepare_v2(db,
                "INSERT INTO assertion_hits(file_id, line, hits, pass, fail)"
                " VALUES(?,?,?,?,?)",
                -1, &stmt, nullptr) == SQLITE_OK) {
            sqlite3_bind_int64(stmt, 1, fid);
            sqlite3_bind_int(stmt, 2, line);
            sqlite3_bind_int64(stmt, 3, static_cast<int64_t>(ah.pass + ah.fail));
            sqlite3_bind_int64(stmt, 4, static_cast<int64_t>(ah.pass));
            sqlite3_bind_int64(stmt, 5, static_cast<int64_t>(ah.fail));
            sqlite3_step(stmt);
            sqlite3_finalize(stmt);
        }
    }

    (void)sqlite3_exec(db, "COMMIT;", nullptr, nullptr, nullptr);
    sqlite3_close(db);
    return true;
}

}  // namespace runtime
}  // namespace devsil
