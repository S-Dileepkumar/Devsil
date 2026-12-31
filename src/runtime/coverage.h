#pragma once
// T-011 — All-in-One Coverage (VER-007, INF-005).
// In-simulation counters: statement (line) hits, bit toggles, assertion pass/fail.
// Batched SQLite write at simulation end. LRU eviction bounds memory (INF-005).
// Apache 2.0; no GPL; RAII; no raw new/delete.
//
// Called by: src/runtime/native_engine.cc (record_hit/toggle/assertion + write_db)
// Reads:  ir::SourceLocation, Stmt::coverage_id (T-011 Phase 1)
// Writes: SQLite DB with coverage_file / line_hits / bit_toggles / assertion_hits

#include <cstdint>
#include <string>
#include <unordered_map>
#include <list>
#include <cstddef>
#include <vector>

#include "../core/ir.h"

namespace devsil {
namespace runtime {

struct CoverageConfig {
    bool enabled = false;                 // master switch (from SimConfig::coverage_enabled)
    std::string output_path;             // SQLite path; empty = default "coverage.db"
    size_t max_memory_bytes = 64u * 1024u * 1024u;  // INF-005 LRU cap (default 4 GiB)
};

class CoverageDatabase {
public:
    explicit CoverageDatabase(CoverageConfig cfg = {});
    ~CoverageDatabase();

    CoverageDatabase(const CoverageDatabase&) = delete;
    CoverageDatabase& operator=(const CoverageDatabase&) = delete;
    CoverageDatabase(CoverageDatabase&&) = default;
    CoverageDatabase& operator=(CoverageDatabase&&) = default;

    // Instrumentation hooks (no-ops when !enabled).
    // coverage_id: T-011 Phase 1 Stmt::coverage_id. 0 = untracked, ignored.
    void record_hit(uint64_t coverage_id);
    // signal_hash: stable hash of hierarchical signal name; bit_index: 0..width-1.
    void record_toggle(uint64_t signal_hash, int bit_index);
    // Register the human-readable hierarchical signal name for a hashed signal ID.
    void record_signal_name(uint64_t signal_hash, const std::string& signal_name);
    void record_assertion(const ir::SourceLocation& loc, bool pass);
    void set_branch_ids(std::vector<uint64_t> branch_ids);
    void record_branch(uint64_t coverage_id, bool condition_true);

    // Batched SQLite write at end-of-run. Returns true on success (or disabled).
    bool write_db();

    // LRU (INF-005): force an eviction pass if estimated memory exceeds cap.
    void set_memory_pressure(size_t estimated_bytes);

    // Register coverage_id -> source location (from the IR) so line_hits can
    // be attributed to a real file:line at write_db() time.
    void set_location_map(std::unordered_map<uint64_t, ir::SourceLocation> loc_map);

    const CoverageConfig& config() const { return config_; }

    // Test/inspection accessors
    size_t line_hits_count() const { return line_hits_.size(); }
    size_t bit_toggles_count() const { return bit_toggles_.size(); }
    size_t assertion_count() const { return assertions_.size(); }
    size_t branch_arms_hit_count() const;
    size_t branch_arms_total_count() const { return branches_.size() * 2; }

private:
    struct LineHit { uint64_t hits = 0; };
    struct BitToggle { uint64_t toggles = 0; };
    struct AssertHit { uint64_t pass = 0; uint64_t fail = 0; };
    struct BranchHit {
        uint64_t true_hits = 0;
        uint64_t false_hits = 0;
    };

    CoverageConfig config_;
    std::unordered_map<uint64_t, LineHit> line_hits_;
    std::unordered_map<uint64_t, BitToggle> bit_toggles_;
    std::unordered_map<std::string, AssertHit> assertions_;
    std::unordered_map<uint64_t, BranchHit> branches_;
    std::unordered_map<uint64_t, std::string> signal_names_;   // masked sig_id -> name
    std::unordered_map<uint64_t, ir::SourceLocation> loc_map_;  // coverage_id -> loc

    // LRU bookkeeping for line_hits_ (INF-005): oldest at the back.
    std::list<uint64_t> lru_list_;
    std::unordered_map<uint64_t, std::list<uint64_t>::iterator> lru_pos_;

    void maybe_evict_lru();
    static std::string assertion_key(const ir::SourceLocation& loc);
};

}  // namespace runtime
}  // namespace devsil
