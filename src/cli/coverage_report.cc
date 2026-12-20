// T-011 Phase 3 — coverage report reader + formatter (VER-007).
// Reads the SQLite DB from CoverageDatabase::write_db() and produces a
// human-readable summary for `devsil ... --coverage <db>`.
//
// Called by: src/main.cpp (prints the report block to stdout)
// Reads:  SQLite tables coverage_file / line_hits / bit_toggles / assertion_hits

#include "coverage_report.h"
#include "sqlite3.h"

#include <cmath>
#include <iomanip>
#include <sstream>

namespace devsil {
namespace cli {

CoverageReport read_coverage_db(const std::string& db_path) {
    CoverageReport rep;
    sqlite3* db = nullptr;
    if (sqlite3_open_v2(db_path.c_str(), &db, SQLITE_OPEN_READONLY, nullptr)
        != SQLITE_OK) {
        return rep;  // db_openable stays false
    }
    rep.db_openable = true;

    // Line coverage: distinct (file,line) rows; covered = hits > 0.
    sqlite3_stmt* st = nullptr;
    if (sqlite3_prepare_v2(db,
            "SELECT COUNT(*), SUM(CASE WHEN hits > 0 THEN 1 ELSE 0 END) "
            "FROM line_hits", -1, &st, nullptr) == SQLITE_OK) {
        if (sqlite3_step(st) == SQLITE_ROW) {
            rep.total_lines = sqlite3_column_int(st, 0);
            rep.covered_lines =
                sqlite3_column_type(st, 1) == SQLITE_NULL
                    ? 0 : static_cast<int>(sqlite3_column_int(st, 1));
        }
        sqlite3_finalize(st);
    }
    if (rep.total_lines > 0) {
        rep.line_pct = 100.0 * rep.covered_lines / rep.total_lines;
    }

    // Assertion coverage.
    st = nullptr;
    if (sqlite3_prepare_v2(db,
            "SELECT COUNT(*), SUM(pass), SUM(fail) FROM assertion_hits",
            -1, &st, nullptr) == SQLITE_OK) {
        if (sqlite3_step(st) == SQLITE_ROW) {
            rep.total_assertions = sqlite3_column_int(st, 0);
            rep.assertion_pass =
                sqlite3_column_type(st, 1) == SQLITE_NULL
                    ? 0 : static_cast<int>(sqlite3_column_int(st, 1));
            rep.assertion_fail =
                sqlite3_column_type(st, 2) == SQLITE_NULL
                    ? 0 : static_cast<int>(sqlite3_column_int(st, 2));
        }
        sqlite3_finalize(st);
    }

    // Bit-toggle coverage.
    st = nullptr;
    if (sqlite3_prepare_v2(db,
            "SELECT COUNT(*), SUM(toggles) FROM bit_toggles",
            -1, &st, nullptr) == SQLITE_OK) {
        if (sqlite3_step(st) == SQLITE_ROW) {
            rep.signals_toggled = sqlite3_column_int(st, 0);
            rep.total_toggles =
                sqlite3_column_type(st, 1) == SQLITE_NULL
                    ? 0 : static_cast<long long>(sqlite3_column_int64(st, 1));
        }
        sqlite3_finalize(st);
    }

    sqlite3_close(db);
    return rep;
}

std::string format_report(const CoverageReport& rep, const std::string& db_path) {
    std::ostringstream out;
    out << "=== DevSil Coverage Report ===\n";
    out << "Database: " << db_path << "\n";
    if (!rep.db_openable) {
        out << "Error: could not open coverage database\n";
        return out.str();
    }

    out << "\n--- Line Coverage ---\n";
    if (rep.total_lines == 0) {
        out << "(no instrumented statements)\n";
    } else {
        out << "  " << rep.covered_lines << "/" << rep.total_lines
            << " lines covered (" << std::fixed << std::setprecision(1)
            << rep.line_pct << "%)\n";
    }

    out << "\n--- Assertion Coverage ---\n";
    if (rep.total_assertions == 0) {
        out << "(no assertions recorded)\n";
    } else {
        out << "  " << rep.total_assertions << " sites: "
            << rep.assertion_pass << " pass, " << rep.assertion_fail << " fail\n";
    }

    out << "\n--- Bit Toggle Coverage ---\n";
    out << "  " << rep.signals_toggled << " (signal,bit) sites, "
        << rep.total_toggles << " total toggles\n";

    return out.str();
}

}  // namespace cli
}  // namespace devsil
