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

void CoverageDatabase::record_signal_name(uint64_t signal_hash,
                                          const std::string& signal_name) {
    if (!config_.enabled || signal_name.empty()) return;
    // Match the 58-bit signal_id written to bit_toggles (key >> 6).
    const uint64_t sig_id = (signal_hash << 6) >> 6;
    signal_names_[sig_id] = signal_name;
}

void CoverageDatabase::record_assertion(const ir::SourceLocation& loc, bool pass) {
    if (!config_.enabled) return;
    auto& a = assertions_[assertion_key(loc)];
    if (pass) a.pass++; else a.fail++;
}

void CoverageDatabase::set_branch_ids(std::vector<uint64_t> branch_ids) {
    branches_.clear();
    branches_.reserve(branch_ids.size());
    for (uint64_t id : branch_ids)
        branches_.try_emplace(id);
}

void CoverageDatabase::record_branch(uint64_t coverage_id, bool condition_true) {
    if (!config_.enabled || coverage_id == 0) return;
    auto it = branches_.find(coverage_id);
    if (it == branches_.end()) return;
    if (condition_true)
        ++it->second.true_hits;
    else
        ++it->second.false_hits;
}

size_t CoverageDatabase::branch_arms_hit_count() const {
    size_t count = 0;
    for (const auto& [id, branch] : branches_) {
        (void)id;
        if (branch.true_hits > 0) ++count;
        if (branch.false_hits > 0) ++count;
    }
    return count;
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
    if (sqlite3_exec(db,
            "PRAGMA journal_mode=OFF; PRAGMA synchronous=OFF; BEGIN TRANSACTION;",
            nullptr, nullptr, nullptr) != SQLITE_OK) {
        std::cerr << "coverage: transaction start failed: "
                  << sqlite3_errmsg(db) << "\n";
        sqlite3_close(db);
        return false;
    }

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
        "CREATE TABLE IF NOT EXISTS signal_map ("
        "  signal_id INTEGER PRIMARY KEY,"
        "  name TEXT NOT NULL); "
        "CREATE TABLE IF NOT EXISTS assertion_hits ("
        "  file_id INTEGER NOT NULL,"
        "  line INTEGER NOT NULL,"
        "  hits INTEGER NOT NULL DEFAULT 0,"
        "  pass INTEGER NOT NULL DEFAULT 0,"
        "  fail INTEGER NOT NULL DEFAULT 0,"
        "  PRIMARY KEY(file_id, line),"
        "  FOREIGN KEY(file_id) REFERENCES coverage_file(id));"
        "CREATE TABLE IF NOT EXISTS branch_hits ("
        "  branch_id INTEGER NOT NULL,"
        "  file_id INTEGER NOT NULL,"
        "  line INTEGER NOT NULL,"
        "  true_hits INTEGER NOT NULL DEFAULT 0,"
        "  false_hits INTEGER NOT NULL DEFAULT 0,"
        "  PRIMARY KEY(file_id, branch_id),"
        "  FOREIGN KEY(file_id) REFERENCES coverage_file(id));";
    if (sqlite3_exec(db, schema, nullptr, nullptr, nullptr) != SQLITE_OK) {
        std::cerr << "coverage: schema creation failed: "
                  << sqlite3_errmsg(db) << "\n";
        (void)sqlite3_exec(db, "ROLLBACK;", nullptr, nullptr, nullptr);
        sqlite3_close(db);
        return false;
    }

    // One output database represents the current simulation run. Use
    // --merge-coverage to combine multiple run databases explicitly.
    const char* clear_run_data =
        "DELETE FROM branch_hits; DELETE FROM assertion_hits; "
        "DELETE FROM bit_toggles; DELETE FROM signal_map; "
        "DELETE FROM line_hits; DELETE FROM coverage_file;";
    if (sqlite3_exec(db, clear_run_data, nullptr, nullptr, nullptr) != SQLITE_OK) {
        std::cerr << "coverage: clearing previous run data failed: "
                  << sqlite3_errmsg(db) << "\n";
        (void)sqlite3_exec(db, "ROLLBACK;", nullptr, nullptr, nullptr);
        sqlite3_close(db);
        return false;
    }

    bool write_ok = true;
    auto mark_write_error = [&](const char* operation) {
        std::cerr << "coverage: " << operation << " failed: "
                  << sqlite3_errmsg(db) << "\n";
        write_ok = false;
    };

    // coverage_id -> (file, line), registered by the engine from the IR.
    auto file_id_of = [&](const char* path_cstr) -> int64_t {
        std::string p(path_cstr);
        int64_t fid = 0;
        sqlite3_stmt* stmt = nullptr;
        if (sqlite3_prepare_v2(db, "SELECT id FROM coverage_file WHERE path = ?",
                               -1, &stmt, nullptr) != SQLITE_OK) {
            mark_write_error("coverage_file lookup prepare");
            return 0;
        }
        sqlite3_bind_text(stmt, 1, p.c_str(), -1, SQLITE_TRANSIENT);
        const int lookup_result = sqlite3_step(stmt);
        if (lookup_result == SQLITE_ROW) {
            fid = sqlite3_column_int64(stmt, 0);
        } else if (lookup_result != SQLITE_DONE) {
            mark_write_error("coverage_file lookup");
        }
        sqlite3_finalize(stmt);
        if (fid == 0) {
            stmt = nullptr;
            if (sqlite3_prepare_v2(db, "INSERT INTO coverage_file(path) VALUES(?)",
                                   -1, &stmt, nullptr) != SQLITE_OK) {
                mark_write_error("coverage_file insert prepare");
                return 0;
            }
            sqlite3_bind_text(stmt, 1, p.c_str(), -1, SQLITE_TRANSIENT);
            if (sqlite3_step(stmt) != SQLITE_DONE)
                mark_write_error("coverage_file insert");
            else
                fid = sqlite3_last_insert_rowid(db);
            sqlite3_finalize(stmt);
        }
        return fid;
    };

    // Persist known instrumented locations even when their hit count is zero.
    // This lets reports distinguish uncovered points from source not tracked
    // by the runtime.
    for (const auto& [cov_id, loc] : loc_map_) {
        (void)cov_id;
        if (loc.file.empty() || loc.line == 0) continue;
        const int64_t fid = file_id_of(loc.file.c_str());
        if (fid == 0) continue;
        sqlite3_stmt* stmt = nullptr;
        if (sqlite3_prepare_v2(db,
                "INSERT OR IGNORE INTO line_hits(file_id, line, hits) VALUES(?,?,0)",
                -1, &stmt, nullptr) != SQLITE_OK) {
            mark_write_error("zero-hit location prepare");
            continue;
        }
        sqlite3_bind_int64(stmt, 1, fid);
        sqlite3_bind_int(stmt, 2, static_cast<int>(loc.line));
        if (sqlite3_step(stmt) != SQLITE_DONE)
            mark_write_error("zero-hit location write");
        sqlite3_finalize(stmt);
    }

    // line_hits: map coverage_id -> SourceLocation (from the engine).
    // UPSERT: several instrumented statements can share one source line;
    // aggregate hits per (file,line) row instead of losing the collision.
    for (const auto& [cov_id, hit] : line_hits_) {
        auto loc_it = loc_map_.find(cov_id);
        if (loc_it == loc_map_.end()) continue;  // evicted/unknown: skip
        const ir::SourceLocation& loc = loc_it->second;
        if (loc.file.empty() || loc.line == 0) continue;
        int64_t fid = file_id_of(loc.file.c_str());
        if (fid == 0) continue;
        sqlite3_stmt* stmt = nullptr;
        if (sqlite3_prepare_v2(db,
                "INSERT INTO line_hits(file_id, line, hits) VALUES(?,?,?) "
                "ON CONFLICT(file_id, line) DO UPDATE SET hits = "
                "line_hits.hits + excluded.hits",
                -1, &stmt, nullptr) != SQLITE_OK) {
            mark_write_error("line_hits prepare");
            continue;
        }
        sqlite3_bind_int64(stmt, 1, fid);
        sqlite3_bind_int(stmt, 2, static_cast<int>(loc.line));
        sqlite3_bind_int64(stmt, 3, static_cast<int64_t>(hit.hits));
        if (sqlite3_step(stmt) != SQLITE_DONE)
            mark_write_error("line_hits write");
        sqlite3_finalize(stmt);
    }

    // signal_map: masked signal_id -> hierarchical signal name.
    for (const auto& [sig_id, name] : signal_names_) {
        sqlite3_stmt* stmt = nullptr;
        if (sqlite3_prepare_v2(db,
                "INSERT OR REPLACE INTO signal_map(signal_id, name) VALUES(?,?)",
                -1, &stmt, nullptr) != SQLITE_OK) {
            mark_write_error("signal_map prepare");
            continue;
        }
        sqlite3_bind_int64(stmt, 1, static_cast<int64_t>(sig_id));
        sqlite3_bind_text(stmt, 2, name.c_str(), -1, SQLITE_TRANSIENT);
        if (sqlite3_step(stmt) != SQLITE_DONE)
            mark_write_error("signal_map write");
        sqlite3_finalize(stmt);
    }

    // bit_toggles: decode packed key.
    for (const auto& [key, bt] : bit_toggles_) {
        uint64_t sig_id = key >> 6;
        int bit = static_cast<int>(key & 0x3F);
        sqlite3_stmt* stmt = nullptr;
        if (sqlite3_prepare_v2(db,
                "INSERT INTO bit_toggles(signal_id, bit, toggles) VALUES(?,?,?)",
                -1, &stmt, nullptr) != SQLITE_OK) {
            mark_write_error("bit_toggles prepare");
            continue;
        }
        sqlite3_bind_int64(stmt, 1, static_cast<int64_t>(sig_id));
        sqlite3_bind_int(stmt, 2, bit);
        sqlite3_bind_int64(stmt, 3, static_cast<int64_t>(bt.toggles));
        if (sqlite3_step(stmt) != SQLITE_DONE)
            mark_write_error("bit_toggles write");
        sqlite3_finalize(stmt);
    }

    // assertion_hits: key is "file:line".
    for (const auto& [key, ah] : assertions_) {
        size_t colon = key.rfind(':');
        if (colon == std::string::npos) continue;
        std::string file = key.substr(0, colon);
        int line = 0;
        try {
            line = std::stoi(key.substr(colon + 1));
        } catch (...) {
            mark_write_error("invalid assertion source location");
            continue;
        }
        int64_t fid = file_id_of(file.c_str());
        if (fid == 0) continue;
        sqlite3_stmt* stmt = nullptr;
        if (sqlite3_prepare_v2(db,
                "INSERT INTO assertion_hits(file_id, line, hits, pass, fail)"
                " VALUES(?,?,?,?,?)",
                -1, &stmt, nullptr) != SQLITE_OK) {
            mark_write_error("assertion_hits prepare");
            continue;
        }
        sqlite3_bind_int64(stmt, 1, fid);
        sqlite3_bind_int(stmt, 2, line);
        sqlite3_bind_int64(stmt, 3, static_cast<int64_t>(ah.pass + ah.fail));
        sqlite3_bind_int64(stmt, 4, static_cast<int64_t>(ah.pass));
        sqlite3_bind_int64(stmt, 5, static_cast<int64_t>(ah.fail));
        if (sqlite3_step(stmt) != SQLITE_DONE)
            mark_write_error("assertion_hits write");
        sqlite3_finalize(stmt);
    }

    for (const auto& [branch_id, branch] : branches_) {
        auto loc_it = loc_map_.find(branch_id);
        if (loc_it == loc_map_.end()) continue;
        const ir::SourceLocation& loc = loc_it->second;
        if (loc.file.empty() || loc.line == 0) continue;
        const int64_t fid = file_id_of(loc.file.c_str());
        if (fid == 0) continue;
        sqlite3_stmt* stmt = nullptr;
        if (sqlite3_prepare_v2(db,
                "INSERT INTO branch_hits(branch_id, file_id, line, true_hits, false_hits)"
                " VALUES(?,?,?,?,?) ON CONFLICT(file_id, branch_id) DO UPDATE SET "
                "true_hits = branch_hits.true_hits + excluded.true_hits, "
                "false_hits = branch_hits.false_hits + excluded.false_hits",
                -1, &stmt, nullptr) != SQLITE_OK) {
            mark_write_error("branch_hits prepare");
            continue;
        }
        sqlite3_bind_int64(stmt, 1, static_cast<int64_t>(branch_id));
        sqlite3_bind_int64(stmt, 2, fid);
        sqlite3_bind_int(stmt, 3, static_cast<int>(loc.line));
        sqlite3_bind_int64(stmt, 4, static_cast<int64_t>(branch.true_hits));
        sqlite3_bind_int64(stmt, 5, static_cast<int64_t>(branch.false_hits));
        if (sqlite3_step(stmt) != SQLITE_DONE)
            mark_write_error("branch_hits write");
        sqlite3_finalize(stmt);
    }

    if (write_ok) {
        if (sqlite3_exec(db, "COMMIT;", nullptr, nullptr, nullptr) != SQLITE_OK) {
            mark_write_error("transaction commit");
            (void)sqlite3_exec(db, "ROLLBACK;", nullptr, nullptr, nullptr);
        }
    } else {
        (void)sqlite3_exec(db, "ROLLBACK;", nullptr, nullptr, nullptr);
    }
    sqlite3_close(db);
    return write_ok;
}

}  // namespace runtime
}  // namespace devsil
