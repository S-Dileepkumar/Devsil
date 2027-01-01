#pragma once
// T-011 Phase 3 — coverage report generation (VER-007).
// Reads the SQLite coverage DB written by CoverageDatabase and formats a
// human-readable summary and an offline, self-contained HTML report.
//
// Called by: src/main.cpp (--coverage path), tests/unit/coverage_cli_test.cpp

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace devsil {
namespace cli {

struct CoverageLineReport {
    uint32_t line = 0;
    uint64_t hits = 0;
    bool instrumented = false;
    uint64_t assertion_hits = 0;
    uint64_t assertion_pass = 0;
    uint64_t assertion_fail = 0;
};

struct CoverageFileReport {
    std::string path;
    std::map<uint32_t, CoverageLineReport> lines;
    std::vector<std::string> source_lines;
    bool source_available = false;
};

struct CoverageToggleReport {
    uint64_t signal_id = 0;
    std::string signal_name;
    int bit = 0;
    uint64_t toggles = 0;
};

struct CoverageBranchReport {
    uint64_t id = 0;
    std::string file;
    uint32_t line = 0;
    uint64_t true_hits = 0;
    uint64_t false_hits = 0;
};

struct CoverageReport {
    bool db_openable = false;
    std::string error_message;
    int total_lines = 0;        // distinct (file,line) rows in line_hits
    int covered_lines = 0;      // rows with hits > 0
    int total_assertions = 0;  // rows in assertion_hits
    int assertion_pass = 0;
    int assertion_fail = 0;
    int signals_toggled = 0;   // distinct (signal_id,bit) rows in bit_toggles
    long long total_toggles = 0;
    double line_pct = 0.0;
    std::vector<CoverageFileReport> files;
    std::vector<CoverageToggleReport> toggles;
    std::vector<CoverageBranchReport> branches;
};

// Read the coverage DB at db_path into a report. Returns a report with
// db_openable=false if the file is missing/unreadable (not a crash).
CoverageReport read_coverage_db(const std::string& db_path);

// Format the report as a printable block (VER-007 "prints per-file
// covered/uncovered counts").
std::string format_report(const CoverageReport& rep, const std::string& db_path);

// Write a self-contained HTML report. Metrics that the simulation did not
// collect are identified as unavailable rather than reported as zero.
bool write_html_report(const CoverageReport& report,
                       const std::string& db_path,
                       const std::string& html_path,
                       const std::string& tool_version,
                       bool branch_coverage_enabled,
                       uint64_t branch_arms_hit,
                       uint64_t branch_arms_total);

// T-053: Export coverage data to UCIS 1.0 XML format.
// Generates clean-room XML from measured SQLite coverage data.
bool write_ucis_xml(const CoverageReport& report,
                    const std::string& db_path,
                    const std::string& xml_path,
                    const std::string& tool_version);

}  // namespace cli
}  // namespace devsil
