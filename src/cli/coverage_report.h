#pragma once
// T-011 Phase 3 — coverage report generation (VER-007).
// Reads the SQLite coverage DB written by CoverageDatabase and formats a
// human-readable summary. No simulation state needed.
//
// Called by: src/main.cpp (--coverage path), tests/unit/coverage_cli_test.cpp

#include <string>

namespace devsil {
namespace cli {

struct CoverageReport {
    bool db_openable = false;
    int total_lines = 0;        // distinct (file,line) rows in line_hits
    int covered_lines = 0;      // rows with hits > 0
    int total_assertions = 0;  // rows in assertion_hits
    int assertion_pass = 0;
    int assertion_fail = 0;
    int signals_toggled = 0;   // distinct (signal_id,bit) rows in bit_toggles
    long long total_toggles = 0;
    double line_pct = 0.0;
};

// Read the coverage DB at db_path into a report. Returns a report with
// db_openable=false if the file is missing/unreadable (not a crash).
CoverageReport read_coverage_db(const std::string& db_path);

// Format the report as a printable block (VER-007 "prints per-file
// covered/uncovered counts").
std::string format_report(const CoverageReport& rep, const std::string& db_path);

}  // namespace cli
}  // namespace devsil
