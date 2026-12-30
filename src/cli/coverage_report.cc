// T-011 Phase 3 — coverage database reader and report exporters.

#include "coverage_report.h"
#include "sqlite3.h"

#include <algorithm>
#include <chrono>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>

namespace devsil {
namespace cli {

namespace {

CoverageFileReport& file_report_for(CoverageReport& report, const std::string& path) {
    const auto it = std::find_if(report.files.begin(), report.files.end(),
        [&](const CoverageFileReport& file) { return file.path == path; });
    if (it != report.files.end()) return *it;
    report.files.push_back(CoverageFileReport{});
    report.files.back().path = path;
    return report.files.back();
}

CoverageLineReport& line_report_for(CoverageFileReport& file, uint32_t line) {
    auto [it, inserted] = file.lines.try_emplace(line);
    if (inserted) it->second.line = line;
    return it->second;
}

void read_source_file(CoverageFileReport& file) {
    std::ifstream source(file.path);
    if (!source.is_open()) return;
    std::string line;
    while (std::getline(source, line)) file.source_lines.push_back(line);
    file.source_available = source.eof();
}

std::string html_escape(const std::string& value) {
    std::string escaped;
    escaped.reserve(value.size());
    for (char ch : value) {
        switch (ch) {
            case '&': escaped += "&amp;"; break;
            case '<': escaped += "&lt;"; break;
            case '>': escaped += "&gt;"; break;
            case '"': escaped += "&quot;"; break;
            case '\'': escaped += "&#39;"; break;
            default: escaped.push_back(ch); break;
        }
    }
    return escaped;
}

std::string generation_time_utc() {
    const std::time_t now = std::chrono::system_clock::to_time_t(
        std::chrono::system_clock::now());
    std::tm utc {};
#if defined(_WIN32)
    gmtime_s(&utc, &now);
#else
    gmtime_r(&now, &utc);
#endif
    std::ostringstream out;
    out << std::put_time(&utc, "%Y-%m-%d %H:%M:%S UTC");
    return out.str();
}

bool validate_query(sqlite3* db, const char* query, std::string& error) {
    sqlite3_stmt* statement = nullptr;
    if (sqlite3_prepare_v2(db, query, -1, &statement, nullptr) != SQLITE_OK) {
        error = sqlite3_errmsg(db);
        return false;
    }
    const int step_result = sqlite3_step(statement);
    sqlite3_finalize(statement);
    if (step_result != SQLITE_DONE) {
        error = sqlite3_errmsg(db);
        return false;
    }
    return true;
}

const char* coverage_level(double pct) {
    if (pct >= 90.0) return "high";
    if (pct >= 60.0) return "medium";
    return "low";
}

}  // namespace

CoverageReport read_coverage_db(const std::string& db_path) {
    CoverageReport rep;
    sqlite3* db = nullptr;
    if (sqlite3_open_v2(db_path.c_str(), &db, SQLITE_OPEN_READONLY, nullptr) != SQLITE_OK) {
        rep.error_message = db ? sqlite3_errmsg(db) : "unable to open database";
        if (db) sqlite3_close(db);
        return rep;
    }
    const char* required_queries[] = {
        "SELECT f.path, l.line, l.hits FROM line_hits l "
            "JOIN coverage_file f ON f.id = l.file_id LIMIT 0",
        "SELECT f.path, a.line, a.hits, a.pass, a.fail FROM assertion_hits a "
            "JOIN coverage_file f ON f.id = a.file_id LIMIT 0",
        "SELECT signal_id, bit, toggles FROM bit_toggles LIMIT 0"
    };
    for (const char* query : required_queries) {
        if (!validate_query(db, query, rep.error_message)) {
            sqlite3_close(db);
            return rep;
        }
    }
    rep.db_openable = true;

    sqlite3_stmt* st = nullptr;
    if (sqlite3_prepare_v2(db,
            "SELECT f.path, l.line, l.hits FROM line_hits l "
            "JOIN coverage_file f ON f.id = l.file_id ORDER BY f.path, l.line",
            -1, &st, nullptr) == SQLITE_OK) {
        int step_result = SQLITE_OK;
        while ((step_result = sqlite3_step(st)) == SQLITE_ROW) {
            const auto* path_text = sqlite3_column_text(st, 0);
            if (!path_text) continue;
            const std::string path(reinterpret_cast<const char*>(path_text));
            const auto line_number = static_cast<uint32_t>(sqlite3_column_int(st, 1));
            const uint64_t hits = static_cast<uint64_t>(sqlite3_column_int64(st, 2));
            auto& file = file_report_for(rep, path);
            auto& line = line_report_for(file, line_number);
            line.hits = hits;
            line.instrumented = true;
            ++rep.total_lines;
            if (hits > 0) ++rep.covered_lines;
        }
        if (step_result != SQLITE_DONE) {
            rep.db_openable = false;
            rep.error_message = sqlite3_errmsg(db);
        }
        sqlite3_finalize(st);
    }
    if (rep.total_lines > 0)
        rep.line_pct = 100.0 * rep.covered_lines / rep.total_lines;

    st = nullptr;
    if (sqlite3_prepare_v2(db,
            "SELECT f.path, a.line, a.hits, a.pass, a.fail FROM assertion_hits a "
            "JOIN coverage_file f ON f.id = a.file_id ORDER BY f.path, a.line",
            -1, &st, nullptr) == SQLITE_OK) {
        int step_result = SQLITE_OK;
        while ((step_result = sqlite3_step(st)) == SQLITE_ROW) {
            const auto* path_text = sqlite3_column_text(st, 0);
            if (!path_text) continue;
            const std::string path(reinterpret_cast<const char*>(path_text));
            const auto line_number = static_cast<uint32_t>(sqlite3_column_int(st, 1));
            auto& line = line_report_for(file_report_for(rep, path), line_number);
            line.assertion_hits = static_cast<uint64_t>(sqlite3_column_int64(st, 2));
            line.assertion_pass = static_cast<uint64_t>(sqlite3_column_int64(st, 3));
            line.assertion_fail = static_cast<uint64_t>(sqlite3_column_int64(st, 4));
            ++rep.total_assertions;
            rep.assertion_pass += static_cast<int>(line.assertion_pass);
            rep.assertion_fail += static_cast<int>(line.assertion_fail);
        }
        if (step_result != SQLITE_DONE) {
            rep.db_openable = false;
            rep.error_message = sqlite3_errmsg(db);
        }
        sqlite3_finalize(st);
    }

    st = nullptr;
    if (sqlite3_prepare_v2(db,
            "SELECT signal_id, bit, toggles FROM bit_toggles ORDER BY signal_id, bit",
            -1, &st, nullptr) == SQLITE_OK) {
        int step_result = SQLITE_OK;
        while ((step_result = sqlite3_step(st)) == SQLITE_ROW) {
            CoverageToggleReport toggle;
            toggle.signal_id = static_cast<uint64_t>(sqlite3_column_int64(st, 0));
            toggle.bit = sqlite3_column_int(st, 1);
            toggle.toggles = static_cast<uint64_t>(sqlite3_column_int64(st, 2));
            rep.toggles.push_back(toggle);
            rep.total_toggles += static_cast<long long>(toggle.toggles);
        }
        if (step_result != SQLITE_DONE) {
            rep.db_openable = false;
            rep.error_message = sqlite3_errmsg(db);
        }
        sqlite3_finalize(st);
    }
    rep.signals_toggled = static_cast<int>(rep.toggles.size());

    st = nullptr;
    if (sqlite3_prepare_v2(db,
            "SELECT branch_id, f.path, b.line, b.true_hits, b.false_hits "
            "FROM branch_hits b JOIN coverage_file f ON f.id = b.file_id "
            "ORDER BY f.path, b.line, b.branch_id",
            -1, &st, nullptr) == SQLITE_OK) {
        int step_result = SQLITE_OK;
        while ((step_result = sqlite3_step(st)) == SQLITE_ROW) {
            const auto* path_text = sqlite3_column_text(st, 1);
            if (!path_text) continue;
            CoverageBranchReport branch;
            branch.id = static_cast<uint64_t>(sqlite3_column_int64(st, 0));
            branch.file = reinterpret_cast<const char*>(path_text);
            branch.line = static_cast<uint32_t>(sqlite3_column_int(st, 2));
            branch.true_hits = static_cast<uint64_t>(sqlite3_column_int64(st, 3));
            branch.false_hits = static_cast<uint64_t>(sqlite3_column_int64(st, 4));
            rep.branches.push_back(std::move(branch));
        }
        if (step_result != SQLITE_DONE) {
            rep.db_openable = false;
            rep.error_message = sqlite3_errmsg(db);
        }
        sqlite3_finalize(st);
    }
    sqlite3_close(db);

    for (auto& file : rep.files) read_source_file(file);
    return rep;
}

std::string format_report(const CoverageReport& rep, const std::string& db_path) {
    std::ostringstream out;
    out << "=== DevSil Coverage Report ===\n";
    out << "Database: " << db_path << "\n";
    if (!rep.db_openable) {
        out << "Error: could not read coverage database";
        if (!rep.error_message.empty()) out << ": " << rep.error_message;
        out << "\n";
        return out.str();
    }

    out << "\n--- Instrumented Source-Line Coverage ---\n";
    if (rep.total_lines == 0) {
        out << "(no instrumented source locations)\n";
    } else {
        out << "  " << rep.covered_lines << "/" << rep.total_lines
            << " locations covered (" << std::fixed << std::setprecision(1)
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

bool write_html_report(const CoverageReport& report,
                       const std::string& db_path,
                       const std::string& html_path,
                       const std::string& tool_version,
                       bool branch_coverage_enabled,
                       uint64_t branch_arms_hit,
                       uint64_t branch_arms_total) {
    std::ofstream out(html_path, std::ios::binary | std::ios::trunc);
    if (!out.is_open()) return false;

    const double branch_pct = branch_arms_total == 0
        ? 0.0
        : 100.0 * static_cast<double>(branch_arms_hit) /
              static_cast<double>(branch_arms_total);
    const std::string generated = generation_time_utc();

    out << "<!doctype html>\n<html lang=\"en\"><head><meta charset=\"utf-8\">"
        << "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">"
        << "<title>DevSil Coverage Report</title><style>"
        << ":root{color-scheme:light;--ink:#172033;--muted:#667085;--line:#dce3ed;"
        << "--panel:#fff;--page:#f3f6fa;--green:#16803c;--green-bg:#e7f6ec;"
        << "--yellow:#9a6700;--yellow-bg:#fff4ce;--red:#b42318;--red-bg:#feeceb;"
        << "--blue:#175cd3}*{box-sizing:border-box}body{margin:0;background:var(--page);"
        << "color:var(--ink);font:15px/1.55 system-ui,-apple-system,Segoe UI,sans-serif}"
        << "header{background:linear-gradient(120deg,#32106e,#6d28d9);color:#fff;padding:2rem}"
        << "header p{color:#e9ddff;margin:.3rem 0}.wrap{max-width:1440px;margin:1.5rem auto;"
        << "padding:0 1rem}.cards{display:grid;"
        << "grid-template-columns:repeat(auto-fit,minmax(190px,1fr));"
        << "gap:1rem;margin-bottom:1rem}.card,section,.file{background:var(--panel);"
        << "border:1px solid var(--line);border-radius:10px;box-shadow:0 2px 6px #10203a0a}"
        << ".card{padding:1rem}.card .label{color:var(--muted);font-size:.82rem}"
        << ".card strong{display:block;font-size:1.55rem;margin-top:.2rem}"
        << ".high{color:var(--green)}.medium{color:var(--yellow)}.low{color:var(--red)}"
        << ".unavailable{color:var(--muted)}section{padding:1rem 1.25rem;margin:1rem 0}"
        << "h1{margin:0;font-size:2rem}h2{margin:.1rem 0 1rem;font-size:1.35rem}"
        << "h3{margin:.2rem 0 .6rem}p{margin:.5rem 0}.meta{font-size:.9rem;color:#eee}"
        << ".toolbar{display:flex;flex-wrap:wrap;gap:.6rem;margin:.7rem 0 1rem}"
        << "input,select,button{font:inherit;border:1px solid var(--line);border-radius:6px;"
        << "padding:.55rem .7rem;background:#fff;color:var(--ink)}button{cursor:pointer}"
        << ".file{margin:.75rem 0;overflow:hidden}.file summary{cursor:pointer;padding:.85rem 1rem;"
        << "font-weight:650;background:#f8fafc}.file-body{padding:.75rem 1rem;overflow:auto}"
        << "table{border-collapse:collapse;width:100%;font-size:.9rem}th,td{padding:.5rem .65rem;"
        << "border-bottom:1px solid var(--line);text-align:left;vertical-align:top}"
        << "th{position:sticky;top:0;background:#f8fafc}.source{font:13px/1.5 ui-monospace,"
        << "SFMono-Regular,Consolas,monospace;white-space:pre-wrap;overflow-wrap:anywhere}"
        << ".line-no{color:var(--muted);text-align:right;width:4.5rem}"
        << ".covered{background:var(--green-bg)}"
        << ".uncovered{background:var(--red-bg)}.not-instrumented{color:#738096}"
        << ".badge{display:inline-block;border-radius:999px;padding:.12rem .5rem;font-size:.78rem;"
        << "font-weight:650}.badge.covered{color:var(--green)}.badge.uncovered{color:var(--red)}"
        << ".badge.not-instrumented{color:var(--muted);background:#eef1f5}"
        << ".notice{border-left:4px solid"
        << " #d97706;background:#fff8e8;padding:.8rem 1rem}.error{color:var(--red)}"
        << ".actions{display:flex;gap:.6rem;justify-content:flex-end;margin-bottom:.75rem}"
        << "footer{text-align:center;color:var(--muted);padding:1.5rem}"
        << "@media print{body{background:#fff;font-size:10pt}.wrap{max-width:none;margin:0}"
        << ".toolbar,.actions{display:none}.card,.file,section{box-shadow:none;break-inside:avoid}"
        << ".file>summary{background:#fff}.file:not([open])>.file-body{display:block}"
        << "header{background:#fff;color:#111;border-bottom:2px solid #333}header p{color:#333}}"
        << "</style></head><body><header><h1>DevSil Coverage Report</h1>"
        << "<p>Simulation coverage data with explicit instrumentation boundaries</p>"
        << "<p class=\"meta\">Generated " << html_escape(generated)
        << " · DevSil " << html_escape(tool_version) << " · Database "
        << html_escape(db_path) << "</p></header><main class=\"wrap\">";

    if (!report.db_openable) {
        out << "<section><h2 class=\"error\">Coverage database unavailable</h2>"
            << "<p>" << html_escape(report.error_message)
            << ". No coverage score "
            << "is inferred.</p></section>";
    } else {
        out << "<div class=\"actions\"><button onclick=\"window.print()\">Print / Save PDF</button>"
            << "</div><div class=\"cards\">";
        out << "<article class=\"card\"><span class=\"label\">Instrumented source locations</span>";
        if (report.total_lines == 0) {
            out << "<strong class=\"unavailable\">N/A</strong>"
                << "<span>No instrumented locations</span></article>";
        } else {
            out << "<strong class=\"" << coverage_level(report.line_pct) << "\">"
                << report.covered_lines << " / " << report.total_lines << "</strong>"
                << "<span>" << std::fixed << std::setprecision(1)
                << report.line_pct << "% hit</span></article>";
        }
        out << "<article class=\"card\"><span class=\"label\">Branch arms</span><strong class=\"";
        if (!branch_coverage_enabled || branch_arms_total == 0)
            out << "unavailable\">N/A</strong><span>"
                << (branch_coverage_enabled ? "No branch points" : "Not enabled")
                << "</span></article>";
        else
            out << coverage_level(branch_pct) << "\">" << branch_arms_hit << " / "
                << branch_arms_total << "</strong><span>" << std::fixed
                << std::setprecision(1) << branch_pct << "% hit</span></article>";
        out << "<article class=\"card\"><span class=\"label\">Assertion sites</span><strong>"
            << report.total_assertions << "</strong><span>" << report.assertion_pass
            << " pass · " << report.assertion_fail << " fail</span></article>"
            << "<article class=\"card\"><span class=\"label\">Tracked signal bits</span><strong>"
            << report.signals_toggled << "</strong><span>" << report.total_toggles
            << " total toggles</span></article>"
            << "<article class=\"card\"><span class=\"label\">Functional coverage</span>"
            << "<strong class=\"unavailable\">N/A</strong><span>Not collected</span></article>"
            << "</div>";

        out << "<section><h2>Coverage scope and metric status</h2>"
            << "<p class=\"notice\">Only instrumented locations are scored. Source lines "
            << "without a coverage record are shown as <strong>not instrumented</strong>, "
            << "not uncovered. Location precision is limited to the source locations "
            << "currently carried by DevSil's IR; current procedural statements use "
            << "their enclosing procedural-block location, not an exact statement line."
            << "</p><table><thead><tr><th>Metric</th>"
            << "<th>Status</th><th>Meaning</th></tr></thead><tbody>"
            << "<tr><td>Source-line hits</td><td>Measured</td><td>Hit counts for "
            << "instrumented IR source locations.</td></tr>"
            << "<tr><td>Decision / branch arms</td><td>"
            << (branch_coverage_enabled ? "Measured" : "Not enabled")
            << "</td><td>True/false outcomes for instrumented if decisions; per-decision "
            << "rows are listed below when present.</td></tr>"
            << "<tr><td>Assertion outcomes</td><td>Measured</td><td>Recorded assertion "
            << "pass/fail totals by source location.</td></tr>"
            << "<tr><td>Signal toggles</td><td>Measured</td><td>Bit transition counts. "
            << "Current database stores hashed signal IDs, not signal names.</td></tr>"
            << "<tr><td>Condition, function/method, path, FSM, expression</td>"
            << "<td>Not collected</td><td>No corresponding counters are stored by the "
            << "current runtime.</td></tr>"
            << "<tr><td>Covergroups, coverpoints, crosses, bins, goals</td>"
            << "<td>Not collected</td><td>No functional-coverage sample/bin data is "
            << "available; no functional score is fabricated.</td></tr>"
            << "</tbody></table></section>";

        out << "<section id=\"source-detail\"><h2>Source files and line detail</h2>"
            << "<div class=\"toolbar\"><input id=\"coverage-search\" type=\"search\" "
            << "placeholder=\"Search file names or source lines\" aria-label=\"Search coverage\">"
            << "<select id=\"coverage-filter\" aria-label=\"Filter line status\">"
            << "<option value=\"all\">All lines</option><option value=\"covered\">Covered</option>"
            << "<option value=\"uncovered\">Uncovered instrumented</option>"
            << "<option value=\"not-instrumented\">Not instrumented</option></select></div>";
        if (report.files.empty()) {
            out << "<p>No source locations were recorded.</p>";
        }
        for (size_t file_index = 0; file_index < report.files.size(); ++file_index) {
            const auto& file = report.files[file_index];
            out << "<details class=\"file\" open><summary>" << html_escape(file.path)
                << " · " << file.lines.size() << " tracked locations"
                << (file.source_available ? "" : " · source unavailable")
                << "</summary><div class=\"file-body\">";
            if (file.source_available) {
                out << "<table class=\"source-table\"><thead><tr><th>Line</th><th>Status</th>"
                    << "<th>Hits</th><th>Assertions</th><th>Source</th></tr></thead><tbody>";
                for (size_t index = 0; index < file.source_lines.size(); ++index) {
                    const uint32_t line_number = static_cast<uint32_t>(index + 1);
                    const auto found = file.lines.find(line_number);
                    const bool instrumented =
                        found != file.lines.end() && found->second.instrumented;
                    const bool covered = instrumented && found->second.hits > 0;
                    const char* state = !instrumented
                        ? "not-instrumented"
                        : (covered ? "covered" : "uncovered");
                    const CoverageLineReport* metrics =
                        found == file.lines.end() ? nullptr : &found->second;
                    out << "<tr class=\"coverage-line " << state << "\" data-state=\""
                        << state << "\"><td class=\"line-no\">" << line_number
                        << "</td><td><span class=\"badge " << state << "\">"
                        << (instrumented ? (covered ? "Covered" : "Uncovered")
                                         : "Not instrumented")
                        << "</span></td><td>"
                        << (instrumented ? std::to_string(metrics->hits) : "—")
                        << "</td><td>";
                    if (metrics && metrics->assertion_hits > 0) {
                        out << metrics->assertion_hits << " ("
                            << metrics->assertion_pass << " pass, "
                            << metrics->assertion_fail << " fail)";
                    } else {
                        out << "—";
                    }
                    out << "</td><td class=\"source\">"
                        << html_escape(file.source_lines[index]) << "</td></tr>";
                }
                out << "</tbody></table>";
            } else {
                out << "<table><thead><tr><th>Line</th><th>Line coverage</th>"
                    << "<th>Hits</th><th>Assertion hits</th></tr></thead><tbody>";
                for (const auto& [line_number, metrics] : file.lines) {
                    const bool covered = metrics.instrumented && metrics.hits > 0;
                    out << "<tr class=\"coverage-line "
                        << (metrics.instrumented ? (covered ? "covered" : "uncovered")
                                                 : "not-instrumented")
                        << "\" data-state=\""
                        << (metrics.instrumented ? (covered ? "covered" : "uncovered")
                                                 : "not-instrumented")
                        << "\"><td>" << line_number << "</td><td>"
                        << (metrics.instrumented ? (covered ? "Covered" : "Uncovered")
                                                 : "Not instrumented")
                        << "</td><td>" << (metrics.instrumented
                            ? std::to_string(metrics.hits) : "—")
                        << "</td><td>" << metrics.assertion_hits << "</td></tr>";
                }
                out << "</tbody></table>";
            }
            out << "</div></details>";
        }
        out << "</section>";

        out << "<section id=\"branch-detail\"><h2>Decision / branch detail</h2>";
        if (!branch_coverage_enabled) {
            out << "<p class=\"unavailable\">Branch collection was not enabled for this run.</p>";
        } else if (report.branches.empty()) {
            out << "<p class=\"unavailable\">No conditional branches were recorded.</p>";
        } else {
            out << "<table><thead><tr><th>Source</th><th>Decision ID</th>"
                << "<th>True hits</th><th>False hits</th><th>True status</th>"
                << "<th>False status</th></tr></thead><tbody>";
            for (const auto& branch : report.branches) {
                out << "<tr><td>" << html_escape(branch.file) << ':'
                    << branch.line << "</td><td>" << branch.id << "</td><td>"
                    << branch.true_hits << "</td><td>" << branch.false_hits
                    << "</td><td>" << (branch.true_hits ? "Covered" : "Uncovered")
                    << "</td><td>" << (branch.false_hits ? "Covered" : "Uncovered")
                    << "</td></tr>";
            }
            out << "</tbody></table>";
        }
        out << "</section>";

        out << "<section><h2>Signal toggle detail</h2>";
        if (report.toggles.empty()) {
            out << "<p>No signal-bit transitions were recorded.</p>";
        } else {
            out << "<table><thead><tr><th>Signal ID (hashed)</th><th>Bit</th>"
                << "<th>Toggle hits</th></tr></thead><tbody>";
            for (const auto& toggle : report.toggles) {
                out << "<tr><td>" << toggle.signal_id << "</td><td>" << toggle.bit
                    << "</td><td>" << toggle.toggles << "</td></tr>";
            }
            out << "</tbody></table>";
        }
        out << "</section>";

        out << "<section><h2>Functional coverage</h2><p class=\"notice\">Functional "
            << "coverage is unavailable for this run. DevSil currently records no "
            << "covergroup, coverpoint, cross, bin, illegal-bin, ignore-bin, auto-bin, "
            << "goal, or threshold samples. This is <strong>not a zero-percent score</strong>; "
            << "the measurement is not implemented.</p></section>";
    }

    out << "<footer>DevSil · Offline self-contained report · Generated "
        << html_escape(generated) << "</footer><script>"
        << "const q=document.getElementById('coverage-search');"
        << "const f=document.getElementById('coverage-filter');"
        << "function applyFilters(){const term=q.value.toLowerCase();const state=f.value;"
        << "document.querySelectorAll('.file').forEach(file=>{const name=file.querySelector("
        << "'summary').textContent.toLowerCase();let visible=false;"
        << "file.querySelectorAll('.coverage-line').forEach(r=>{const stateOk=state==='all'||"
        << "r.dataset.state===state;const text=r.textContent.toLowerCase();"
        << "const match=stateOk&&(!term||name.includes(term)||text.includes(term));"
        << "r.hidden=!match;if(match)visible=true;});file.hidden=!!term&&!name.includes(term)"
        << "&&!visible;});}"
        << "if(q&&f){q.addEventListener('input',applyFilters);"
        << "f.addEventListener('change',applyFilters);}</script></main></body></html>";
    out.flush();
    return out.good();
}

}  // namespace cli
}  // namespace devsil
