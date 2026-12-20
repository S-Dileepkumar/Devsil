#pragma once
// T-030 / T-031 — Scale Partitioning, Param-Aware Hash & Multi-Seed Coverage Merge

#include <algorithm>
#include <cstdint>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

namespace devsil::runtime {

// T-030: Static graph partitioning across worker threads (--threads N)
class StaticPartitioner {
public:
    static std::vector<std::vector<std::string>> partition(
        const std::vector<std::string>& nodes, size_t num_threads) {
        const size_t k = std::max<size_t>(1, num_threads);
        std::vector<std::vector<std::string>> buckets(k);
        for (size_t i = 0; i < nodes.size(); ++i) {
            buckets[i % k].push_back(nodes[i]);
        }
        return buckets;
    }

    // FNV-1a deterministic 64-bit parameter signature hash for incremental cache
    static uint64_t param_signature_hash(const std::vector<std::pair<std::string, std::string>>& params) {
        auto sorted = params;
        std::sort(sorted.begin(), sorted.end());
        uint64_t h = 14695981039346656037ULL;
        for (const auto& [k, v] : sorted) {
            for (unsigned char c : k) { h ^= c; h *= 1099511628211ULL; }
            h ^= '='; h *= 1099511628211ULL;
            for (unsigned char c : v) { h ^= c; h *= 1099511628211ULL; }
            h ^= ';'; h *= 1099511628211ULL;
        }
        return h;
    }
};

// T-031: Multi-seed UCIS-style coverage merge & JSON/HTML report export
struct MergedCoverageDb {
    std::unordered_map<std::string, uint64_t> line_hits;
    std::unordered_map<std::string, uint64_t> toggle_hits;

    void merge_from(const MergedCoverageDb& other) {
        for (const auto& [k, v] : other.line_hits) line_hits[k] += v;
        for (const auto& [k, v] : other.toggle_hits) toggle_hits[k] += v;
    }

    double line_coverage_pct() const noexcept {
        if (line_hits.empty()) return 0.0;
        size_t hit = 0;
        for (const auto& [_, v] : line_hits) {
            if (v > 0) ++hit;
        }
        return (100.0 * static_cast<double>(hit)) / static_cast<double>(line_hits.size());
    }

    std::string to_json() const {
        std::ostringstream oss;
        oss << "{\"lines\":" << line_hits.size()
            << ",\"toggles\":" << toggle_hits.size()
            << ",\"line_coverage_pct\":" << line_coverage_pct() << "}";
        return oss.str();
    }

    std::string to_html() const {
        std::ostringstream oss;
        oss << "<html><body><h1>DevSil Coverage Report</h1>"
            << "<p>Lines tracked: " << line_hits.size()
            << " | Line coverage: " << line_coverage_pct() << "%</p>"
            << "<p>Toggle points: " << toggle_hits.size() << "</p>"
            << "</body></html>";
        return oss.str();
    }
};

}  // namespace devsil::runtime
