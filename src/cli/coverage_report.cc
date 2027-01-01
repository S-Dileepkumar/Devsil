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
#include <unordered_map>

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

    // Optional signal_map table (resolves hashed signal_id -> hierarchical name).
    std::unordered_map<uint64_t, std::string> signal_names;
    st = nullptr;
    if (sqlite3_prepare_v2(db, "SELECT signal_id, name FROM signal_map",
                           -1, &st, nullptr) == SQLITE_OK) {
        while (sqlite3_step(st) == SQLITE_ROW) {
            const uint64_t sid = static_cast<uint64_t>(sqlite3_column_int64(st, 0));
            const auto* name_text = sqlite3_column_text(st, 1);
            if (name_text) {
                signal_names[sid] = reinterpret_cast<const char*>(name_text);
            }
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
            auto nit = signal_names.find(toggle.signal_id);
            if (nit != signal_names.end()) {
                toggle.signal_name = nit->second;
            }
            toggle.bit = sqlite3_column_int(st, 1);
            toggle.toggles = static_cast<uint64_t>(sqlite3_column_int64(st, 2));
            rep.toggles.push_back(std::move(toggle));
            rep.total_toggles += static_cast<long long>(rep.toggles.back().toggles);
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
    size_t shown = 0;
    for (const auto& toggle : rep.toggles) {
        if (shown++ >= 20) break;
        const std::string label = !toggle.signal_name.empty()
            ? (toggle.signal_name + "[" + std::to_string(toggle.bit) + "]")
            : ("<id:" + std::to_string(toggle.signal_id) + ">[" +
               std::to_string(toggle.bit) + "]");
        out << "    " << label << ": " << toggle.toggles << " toggles\n";
    }
    if (rep.toggles.size() > 20) {
        out << "    ... (" << (rep.toggles.size() - 20) << " more)\n";
    }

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

    auto fmt_pct = [](double pct) -> std::string {
        std::ostringstream s;
        s << std::fixed << std::setprecision(1) << pct << "%";
        return s.str();
    };
    const std::string lc_summary = report.total_lines == 0 ? "n/d" : fmt_pct(report.line_pct);
    const std::string bc_summary =
        (!branch_coverage_enabled || branch_arms_total == 0) ? "n/d" : fmt_pct(branch_pct);
    const std::string tc_summary =
        report.signals_toggled == 0 ? "n/d" : (std::to_string(report.signals_toggled) + "b");
    const std::string ac_summary =
        report.total_assertions == 0
            ? "n/d"
            : (std::to_string(report.assertion_pass) + "/" + std::to_string(report.total_assertions));

    auto file_counts = [](const CoverageFileReport& file) {
        size_t total = 0, covered = 0;
        for (const auto& [ln, m] : file.lines) {
            (void)ln;
            if (!m.instrumented) continue;
            ++total;
            if (m.hits > 0) ++covered;
        }
        return std::pair<size_t, size_t>{covered, total};
    };

    out << "<!doctype html>\n<html lang=\"en\"><head><meta charset=\"utf-8\">"
        << "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">"
        << "<title>DevSil Coverage Browser</title><style>"
        << ":root{color-scheme:light;--bg:#edf1f5;--panel:#fff;--panel-alt:#f6f8fb;"
        << "--border:#cbd5e1;--border-soft:#e2e8f0;--ink:#142033;--muted:#64748b;"
        << "--brand:#312e81;--brand-2:#4f46e5;--accent:#1d4ed8;"
        << "--cov-bg:#c6f0c2;--cov-ink:#14532d;--part-bg:#fef3c7;--part-ink:#92400e;"
        << "--unc-bg:#fecaca;--unc-ink:#991b1b;--na-bg:#f1f5f9;--na-ink:#64748b}"
        << "*{box-sizing:border-box}html,body{height:100%;margin:0}"
        << "body{background:var(--bg);color:var(--ink);"
        << "font:13px/1.42 system-ui,-apple-system,Segoe UI,Roboto,sans-serif;"
        << "display:flex;flex-direction:column}"
        << ".topbar{background:linear-gradient(90deg,var(--brand),var(--brand-2));color:#fff;"
        << "padding:.55rem .9rem;display:flex;flex-wrap:wrap;align-items:center;"
        << "justify-content:space-between;gap:.6rem;border-bottom:2px solid #1e1b4b}"
        << ".brand{display:flex;align-items:baseline;gap:.6rem}"
        << ".brand h1{margin:0;font-size:1.05rem;font-weight:700;letter-spacing:.01em}"
        << ".brand span{font-size:.78rem;color:#e0e7ff}"
        << ".rollup{font:600 12px/1.2 ui-monospace,SFMono-Regular,Consolas,monospace;"
        << "background:#ffffff1f;border:1px solid #ffffff33;padding:.3rem .55rem;border-radius:5px}"
        << ".top-actions{display:flex;align-items:center;gap:.5rem;font-size:.78rem;color:#e0e7ff}"
        << ".top-actions button{background:#fff;color:var(--brand);border:1px solid #c7d2fe;"
        << "border-radius:4px;padding:.25rem .6rem;font:600 12px/1.2 inherit;cursor:pointer}"
        << ".workbench{flex:1;display:grid;grid-template-columns:300px minmax(0,1fr);"
        << "min-height:0;overflow:hidden}"
        << ".sidebar{background:var(--panel);border-right:1px solid var(--border);"
        << "display:flex;flex-direction:column;min-height:0}"
        << ".side-pane{display:flex;flex-direction:column;min-height:0;border-bottom:1px solid var(--border)}"
        << ".side-pane.design{flex:0 0 38%}.side-pane.hierarchy{flex:1}"
        << ".pane-title{background:var(--panel-alt);border-bottom:1px solid var(--border-soft);"
        << "padding:.32rem .6rem;font-weight:700;font-size:12px;color:#334155;"
        << "display:flex;justify-content:space-between;align-items:center}"
        << ".pane-body{overflow:auto;padding:.35rem .4rem;flex:1}"
        << ".tree-list{list-style:none;margin:0;padding:0}"
        << ".tree-list ul{list-style:none;margin:0;padding-left:.95rem;border-left:1px dotted #cbd5e1}"
        << ".tree-node{display:flex;align-items:center;justify-content:space-between;gap:.4rem;"
        << "padding:.22rem .35rem;border-radius:3px;cursor:pointer;font-size:12px}"
        << ".tree-node:hover{background:#eff6ff}.tree-node.active{background:#dbeafe;font-weight:600}"
        << ".tree-node .lbl{overflow:hidden;text-overflow:ellipsis;white-space:nowrap}"
        << ".tree-node .pct{font:600 11px/1 ui-monospace,SFMono-Regular,Consolas,monospace;white-space:nowrap}"
        << ".side-tabs{display:flex;flex-wrap:wrap;background:#e8edf3;border-top:1px solid var(--border)}"
        << ".side-tab{flex:1 0 auto;border:0;border-right:1px solid var(--border);"
        << "background:transparent;padding:.36rem .45rem;font-size:11px;font-weight:600;"
        << "color:#334155;cursor:pointer}.side-tab:hover{background:#f8fafc}"
        << ".side-tab.active{background:var(--panel);color:var(--accent);box-shadow:inset 0 2px 0 var(--accent)}"
        << ".main{display:flex;flex-direction:column;min-width:0;min-height:0;background:var(--panel)}"
        << ".doc-tabs{display:flex;flex-wrap:wrap;background:#e8edf3;border-bottom:1px solid var(--border);padding:0 .3rem}"
        << ".doc-tab{border:1px solid transparent;border-bottom:0;background:transparent;"
        << "padding:.42rem .75rem;margin-top:.22rem;font-size:12px;font-weight:600;"
        << "color:#475569;cursor:pointer;border-radius:4px 4px 0 0}"
        << ".doc-tab:hover{background:#f1f5f9}.doc-tab.active{background:var(--panel);"
        << "color:var(--ink);border-color:var(--border);position:relative;top:1px}"
        << ".toolbar{display:flex;flex-wrap:wrap;gap:.5rem;align-items:center;"
        << "padding:.45rem .7rem;background:var(--panel-alt);border-bottom:1px solid var(--border-soft)}"
        << ".toolbar input,.toolbar select,.toolbar button{font:inherit;font-size:12px;"
        << "border:1px solid var(--border);border-radius:4px;padding:.28rem .5rem;background:#fff;color:var(--ink)}"
        << ".toolbar button{cursor:pointer}.toolbar input[type=search]{min-width:220px;flex:1}"
        << ".pane-content{flex:1;overflow:auto;padding:.75rem}"
        << ".tab-panel{display:none}.tab-panel.active{display:block}"
        << ".cards{display:grid;grid-template-columns:repeat(auto-fit,minmax(165px,1fr));gap:.6rem;margin-bottom:.8rem}"
        << ".card{border:1px solid var(--border);border-radius:6px;padding:.6rem .75rem;background:var(--panel)}"
        << ".card .label{font-size:11px;color:var(--muted);text-transform:uppercase;letter-spacing:.03em}"
        << ".card strong{display:block;font-size:1.3rem;margin:.15rem 0}"
        << ".bar{height:6px;background:#e2e8f0;border-radius:999px;overflow:hidden;margin-top:.3rem}"
        << ".bar>span{display:block;height:100%}.bar .high{background:#16a34a}.bar .medium{background:#d97706}.bar .low{background:#dc2626}"
        << ".high{color:var(--cov-ink)}.medium{color:var(--part-ink)}.low{color:var(--unc-ink)}.unavailable{color:var(--muted)}"
        << ".notice{border-left:4px solid #d97706;background:#fffbeb;border:1px solid #fde68a;"
        << "border-left-width:4px;padding:.55rem .75rem;margin:.5rem 0 .75rem;border-radius:4px}"
        << ".error{color:var(--unc-ink)}"
        << "table{border-collapse:collapse;width:100%;font-size:12px;background:#fff}"
        << "th,td{border:1px solid var(--border-soft);padding:.3rem .5rem;text-align:left;vertical-align:top}"
        << "th{background:#f1f5f9;font-weight:700;position:sticky;top:0;z-index:1;white-space:nowrap}"
        << "th.sortable{cursor:pointer}th.sortable:hover{background:#e2e8f0}"
        << ".num{text-align:right;font-family:ui-monospace,SFMono-Regular,Consolas,monospace;white-space:nowrap}"
        << ".status-cell{font-weight:700;text-align:center;white-space:nowrap}"
        << ".covered,.status-cell.covered{background:var(--cov-bg);color:var(--cov-ink)}"
        << ".partial,.status-cell.partial{background:var(--part-bg);color:var(--part-ink)}"
        << ".uncovered,.status-cell.uncovered{background:var(--unc-bg);color:var(--unc-ink)}"
        << ".not-instrumented,.status-cell.na{background:var(--na-bg);color:var(--na-ink)}"
        << ".group-row td{background:#9ad898;color:#0f3d14;font-weight:700}"
        << ".file{border:1px solid var(--border);border-radius:5px;margin:.6rem 0;overflow:hidden}"
        << ".file>summary{cursor:pointer;padding:.45rem .7rem;background:#eef2f7;font-weight:700;"
        << "display:flex;justify-content:space-between;gap:.6rem}"
        << ".file-body{overflow:auto}"
        << ".source{font:12px/1.45 ui-monospace,SFMono-Regular,Consolas,monospace;white-space:pre-wrap;overflow-wrap:anywhere}"
        << ".line-no{color:var(--muted);text-align:right;width:3.6rem;font-family:ui-monospace,SFMono-Regular,Consolas,monospace}"
        << ".badge{display:inline-block;border-radius:3px;padding:.06rem .35rem;font-size:11px;font-weight:700}"
        << ".badge.covered{background:var(--cov-bg);color:var(--cov-ink)}"
        << ".badge.uncovered{background:var(--unc-bg);color:var(--unc-ink)}"
        << ".badge.not-instrumented{background:var(--na-bg);color:var(--na-ink)}"
        << "footer{background:var(--panel-alt);border-top:1px solid var(--border);padding:.3rem .8rem;"
        << "font-size:11px;color:var(--muted);display:flex;justify-content:space-between;gap:.6rem}"
        << "@media(max-width:900px){.workbench{grid-template-columns:1fr;overflow:auto}.sidebar{border-right:0;border-bottom:1px solid var(--border)}.side-pane.design,.side-pane.hierarchy{flex:none;max-height:220px}}"
        << "@media print{html,body{height:auto;display:block;background:#fff;font-size:9.5pt}"
        << ".sidebar,.toolbar,.top-actions,.doc-tabs{display:none!important}"
        << ".workbench{display:block;overflow:visible}.pane-content{overflow:visible;padding:0}"
        << ".tab-panel{display:block!important;margin-bottom:1rem;page-break-inside:avoid}"
        << ".file:not([open])>.file-body{display:block}.topbar{background:#fff;color:#111;border-bottom:2px solid #111}"
        << ".brand span,.rollup{color:#111;background:#eee;border-color:#ccc}}"
        << "</style></head><body>";

    out << "<header class=\"topbar\"><div class=\"brand\"><h1>DevSil Coverage Browser</h1>"
        << "<span>DevSil " << html_escape(tool_version) << " · " << html_escape(db_path)
        << "</span></div><div class=\"rollup\">Cumulative : LC " << html_escape(lc_summary)
        << " : BC " << html_escape(bc_summary)
        << " : TC " << html_escape(tc_summary)
        << " : AC " << html_escape(ac_summary)
        << " : FC n/d</div><div class=\"top-actions\"><span>" << html_escape(generated)
        << "</span><button onclick=\"window.print()\">Print / Save PDF</button></div></header>";

    if (!report.db_openable) {
        out << "<main class=\"pane-content\"><div class=\"notice\"><h2 class=\"error\">"
            << "Coverage database unavailable</h2><p>" << html_escape(report.error_message)
            << ". No coverage score is inferred.</p></div></main>";
    } else {
        // Left split-pane EDA browser sidebar
        out << "<div class=\"workbench\"><aside class=\"sidebar\">"
            << "<div class=\"side-pane design\"><div class=\"pane-title\"><span>Design</span>"
            << "<span>" << report.files.size() << " files</span></div>"
            << "<div class=\"pane-body\"><ul class=\"tree-list\">"
            << "<li><div class=\"tree-node active\" data-tab=\"summary\" data-file=\"\">"
            << "<span class=\"lbl\">▾ Σ Cumulative</span>"
            << "<span class=\"pct " << (report.total_lines ? coverage_level(report.line_pct) : "unavailable")
            << "\">" << html_escape(lc_summary) << "</span></div><ul>";
        for (const auto& file : report.files) {
            const auto [cov, tot] = file_counts(file);
            const double fpct = tot == 0 ? 0.0 : (100.0 * cov) / tot;
            const std::string fshort = std::filesystem::path(file.path).filename().string();
            out << "<li><div class=\"tree-node\" data-tab=\"statement\" data-file=\""
                << html_escape(file.path) << "\" title=\"" << html_escape(file.path) << "\">"
                << "<span class=\"lbl\">├─ " << html_escape(fshort) << "</span>"
                << "<span class=\"pct " << (tot ? coverage_level(fpct) : "unavailable") << "\">"
                << (tot ? fmt_pct(fpct) : "n/d") << "</span></div></li>";
        }
        out << "</ul></li></ul></div></div>"
            << "<div class=\"side-pane hierarchy\"><div class=\"pane-title\">"
            << "<span>Hierarchy / Units</span><span>Metrics</span></div>"
            << "<div class=\"pane-body\"><ul class=\"tree-list\">"
            << "<li><div class=\"tree-node\" data-tab=\"statement\"><span class=\"lbl\">▾ Statement / Line</span>"
            << "<span class=\"pct\">" << html_escape(lc_summary) << "</span></div></li>"
            << "<li><div class=\"tree-node\" data-tab=\"branch\"><span class=\"lbl\">├─ Branch / Decision</span>"
            << "<span class=\"pct\">" << html_escape(bc_summary) << "</span></div></li>"
            << "<li><div class=\"tree-node\" data-tab=\"toggle\"><span class=\"lbl\">├─ Bit Toggles</span>"
            << "<span class=\"pct\">" << html_escape(tc_summary) << "</span></div></li>"
            << "<li><div class=\"tree-node\" data-tab=\"assertions\"><span class=\"lbl\">├─ Assertions</span>"
            << "<span class=\"pct\">" << html_escape(ac_summary) << "</span></div></li>"
            << "<li><div class=\"tree-node\" data-tab=\"covergroup\"><span class=\"lbl\">├─ Covergroup (FC)</span>"
            << "<span class=\"pct unavailable\">n/d</span></div></li>"
            << "<li><div class=\"tree-node\" data-tab=\"guidelines\"><span class=\"lbl\">└─ Guidelines &amp; Refs</span>"
            << "<span class=\"pct\">IEEE</span></div></li>"
            << "</ul></div></div>"
            << "<nav class=\"side-tabs\" aria-label=\"Coverage metric tabs\">"
            << "<button class=\"side-tab active\" data-tab=\"summary\">Summary</button>"
            << "<button class=\"side-tab\" data-tab=\"statement\">Statement</button>"
            << "<button class=\"side-tab\" data-tab=\"branch\">Branch</button>"
            << "<button class=\"side-tab\" data-tab=\"toggle\">Toggle</button>"
            << "<button class=\"side-tab\" data-tab=\"covergroup\">Covergroup</button>"
            << "<button class=\"side-tab\" data-tab=\"assertions\">Assertions</button>"
            << "</nav></aside>";

        // Right main workspace
        out << "<main class=\"main\">"
            << "<div class=\"doc-tabs\" role=\"tablist\">"
            << "<button class=\"doc-tab active\" data-tab=\"summary\" role=\"tab\">Summary</button>"
            << "<button class=\"doc-tab\" data-tab=\"statement\" role=\"tab\">Statement / Line</button>"
            << "<button class=\"doc-tab\" data-tab=\"branch\" role=\"tab\">Branch</button>"
            << "<button class=\"doc-tab\" data-tab=\"toggle\" role=\"tab\">Toggle</button>"
            << "<button class=\"doc-tab\" data-tab=\"assertions\" role=\"tab\">Assertions</button>"
            << "<button class=\"doc-tab\" data-tab=\"covergroup\" role=\"tab\">Covergroup</button>"
            << "<button class=\"doc-tab\" data-tab=\"guidelines\" role=\"tab\">Guidelines</button>"
            << "</div>"
            << "<div class=\"toolbar\">"
            << "<input id=\"coverage-search\" type=\"search\" placeholder=\"Search files, locations, source lines, or IDs...\" aria-label=\"Search coverage\">"
            << "<select id=\"coverage-filter\" aria-label=\"Filter line status\">"
            << "<option value=\"all\">All states</option>"
            << "<option value=\"covered\">Covered</option>"
            << "<option value=\"uncovered\">Uncovered</option>"
            << "<option value=\"not-instrumented\">Not instrumented</option></select>"
            << "<button type=\"button\" id=\"btn-expand\">Expand All</button>"
            << "<button type=\"button\" id=\"btn-collapse\">Collapse All</button>"
            << "</div><div class=\"pane-content\">";

        // TAB 1: SUMMARY
        out << "<section class=\"tab-panel active\" id=\"tab-summary\"><div class=\"cards\">";
        out << "<article class=\"card\"><span class=\"label\">Instrumented Lines</span>";
        if (report.total_lines == 0) {
            out << "<strong class=\"unavailable\">N/A</strong><span>No instrumented locations</span></article>";
        } else {
            out << "<strong class=\"" << coverage_level(report.line_pct) << "\">"
                << report.covered_lines << " / " << report.total_lines << "</strong>"
                << "<span>" << html_escape(lc_summary) << " covered</span>"
                << "<div class=\"bar\"><span class=\"" << coverage_level(report.line_pct)
                << "\" style=\"width:" << std::fixed << std::setprecision(1) << report.line_pct
                << "%\"></span></div></article>";
        }
        out << "<article class=\"card\"><span class=\"label\">Branch Arms</span>";
        if (!branch_coverage_enabled || branch_arms_total == 0) {
            out << "<strong class=\"unavailable\">N/A</strong><span>"
                << (branch_coverage_enabled ? "No branch points" : "Not enabled") << "</span></article>";
        } else {
            out << "<strong class=\"" << coverage_level(branch_pct) << "\">"
                << branch_arms_hit << " / " << branch_arms_total << "</strong>"
                << "<span>" << html_escape(bc_summary) << " covered</span>"
                << "<div class=\"bar\"><span class=\"" << coverage_level(branch_pct)
                << "\" style=\"width:" << std::fixed << std::setprecision(1) << branch_pct
                << "%\"></span></div></article>";
        }
        out << "<article class=\"card\"><span class=\"label\">Assertion Sites</span><strong>"
            << report.total_assertions << "</strong><span>" << report.assertion_pass
            << " pass · " << report.assertion_fail << " fail</span></article>"
            << "<article class=\"card\"><span class=\"label\">Signal Bit Toggles</span><strong>"
            << report.signals_toggled << "</strong><span>" << report.total_toggles
            << " total toggles</span></article>"
            << "<article class=\"card\"><span class=\"label\">Functional Coverage</span>"
            << "<strong class=\"unavailable\">n/d</strong><span>Not collected</span></article></div>";

        // Summary tree-table (commercial EDA style)
        out << "<table><thead><tr><th>Coverage Metric / File</th><th class=\"num\">Hits</th>"
            << "<th class=\"num\">Goal / At Least</th><th class=\"status-cell\">Status</th>"
            << "<th>Scope Notes</th></tr></thead><tbody>"
            << "<tr class=\"group-row\"><td>▾ CUMULATIVE SUMMARY</td><td class=\"num\">"
            << report.covered_lines << "/" << report.total_lines
            << "</td><td class=\"num\">100.0%</td><td class=\"status-cell\">"
            << (report.total_lines > 0 && report.covered_lines == report.total_lines ? "Covered" : "Measured")
            << "</td><td>Only instrumented metrics are scored; absent data shown as n/d</td></tr>"
            << "<tr><td>├─ Source-line hits</td><td class=\"num\">"
            << report.covered_lines << "/" << report.total_lines
            << "</td><td class=\"num\">100.0%</td><td class=\"status-cell "
            << (report.total_lines == 0 ? "na" : (report.covered_lines == report.total_lines ? "covered" : "partial"))
            << "\">" << html_escape(lc_summary) << "</td><td>Measured from instrumented IR locations</td></tr>"
            << "<tr><td>├─ Decision / branch arms</td><td class=\"num\">"
            << (branch_coverage_enabled ? (std::to_string(branch_arms_hit) + "/" + std::to_string(branch_arms_total)) : "—")
            << "</td><td class=\"num\">100.0%</td><td class=\"status-cell "
            << ((!branch_coverage_enabled || branch_arms_total == 0) ? "na" : (branch_arms_hit == branch_arms_total ? "covered" : "partial"))
            << "\">" << html_escape(bc_summary) << "</td><td>"
            << (branch_coverage_enabled ? "Measured true/false decision arms" : "Not enabled (--coverage-branch)")
            << "</td></tr>"
            << "<tr><td>├─ Assertion outcomes</td><td class=\"num\">" << report.total_assertions
            << "</td><td class=\"num\">1</td><td class=\"status-cell "
            << (report.total_assertions == 0 ? "na" : (report.assertion_fail > 0 ? "uncovered" : "covered"))
            << "\">" << (report.total_assertions == 0 ? "n/d" : (report.assertion_fail > 0 ? "Fail" : "Pass"))
            << "</td><td>Recorded assertion pass/fail totals by source location</td></tr>"
            << "<tr><td>├─ Signal bit toggles</td><td class=\"num\">" << report.total_toggles
            << "</td><td class=\"num\">1</td><td class=\"status-cell "
            << (report.signals_toggled == 0 ? "na" : "covered") << "\">"
            << (report.signals_toggled == 0 ? "n/d" : "Measured")
            << "</td><td>IEEE 1800 toggle hits with hierarchical signal names</td></tr>"
            << "<tr><td>├─ Expression / Condition / FSM / Path</td><td class=\"num\">—</td>"
            << "<td class=\"num\">—</td><td class=\"status-cell na\">Not collected</td>"
            << "<td>No counters stored by current runtime</td></tr>"
            << "<tr><td>└─ Covergroups / Coverpoints / Crosses</td><td class=\"num\">—</td>"
            << "<td class=\"num\">—</td><td class=\"status-cell na\">Not collected</td>"
            << "<td>No functional-coverage samples recorded; not a 0% score</td></tr>"
            << "</tbody></table>";

        out << "<div class=\"notice\"><strong>Truthful coverage notice:</strong> "
            << "Only instrumented locations are scored. Source lines without a coverage record are shown as "
            << "<strong>not instrumented</strong>, not uncovered. Current procedural statements use their "
            << "enclosing procedural-block location. <strong>100% coverage does not guarantee verification completeness.</strong></div></section>";

        // TAB 2: STATEMENT / LINE + SOURCE VIEW
        out << "<section class=\"tab-panel\" id=\"tab-statement\">";
        if (report.files.empty()) {
            out << "<p class=\"unavailable\">No source locations were recorded.</p>";
        }
        for (const auto& file : report.files) {
            const auto [cov, tot] = file_counts(file);
            const double fpct = tot == 0 ? 0.0 : (100.0 * cov) / tot;
            out << "<details class=\"file\" data-file=\"" << html_escape(file.path) << "\" open><summary>"
                << "<span>" << html_escape(file.path) << " · " << file.lines.size()
                << " tracked locations" << (file.source_available ? "" : " · source unavailable")
                << "</span><span class=\"" << (tot ? coverage_level(fpct) : "unavailable") << "\">"
                << cov << "/" << tot << " (" << (tot ? fmt_pct(fpct) : "n/d") << ")</span></summary>"
                << "<div class=\"file-body\">";
            if (file.source_available) {
                out << "<table class=\"source-table\"><thead><tr><th>Line</th><th>Status</th>"
                    << "<th class=\"num\">Hits</th><th>Assertions</th><th>Source</th></tr></thead><tbody>";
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
                        << "</span></td><td class=\"num\">"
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
                out << "<table><thead><tr><th>Line</th><th>Status</th>"
                    << "<th class=\"num\">Hits</th><th class=\"num\">Assertions</th></tr></thead><tbody>";
                for (const auto& [line_number, metrics] : file.lines) {
                    const bool covered = metrics.instrumented && metrics.hits > 0;
                    const char* state = !metrics.instrumented ? "not-instrumented" : (covered ? "covered" : "uncovered");
                    out << "<tr class=\"coverage-line " << state << "\" data-state=\"" << state
                        << "\"><td class=\"line-no\">" << line_number << "</td><td>"
                        << (metrics.instrumented ? (covered ? "Covered" : "Uncovered") : "Not instrumented")
                        << "</td><td class=\"num\">"
                        << (metrics.instrumented ? std::to_string(metrics.hits) : "—")
                        << "</td><td class=\"num\">" << metrics.assertion_hits << "</td></tr>";
                }
                out << "</tbody></table>";
            }
            out << "</div></details>";
        }
        out << "</section>";

        // TAB 3: BRANCH
        out << "<section class=\"tab-panel\" id=\"tab-branch\">";
        if (!branch_coverage_enabled) {
            out << "<p class=\"unavailable\">Branch collection was not enabled (--coverage-branch).</p>";
        } else if (report.branches.empty()) {
            out << "<p class=\"unavailable\">No conditional branches were recorded.</p>";
        } else {
            out << "<table class=\"sortable-table\"><thead><tr>"
                << "<th class=\"sortable\">Source</th><th class=\"sortable num\">Decision ID</th>"
                << "<th class=\"sortable num\">True hits</th><th class=\"sortable num\">False hits</th>"
                << "<th class=\"status-cell\">True status</th><th class=\"status-cell\">False status</th>"
                << "</tr></thead><tbody>";
            for (const auto& branch : report.branches) {
                out << "<tr class=\"filter-row\"><td>" << html_escape(branch.file) << ':' << branch.line
                    << "</td><td class=\"num\">" << branch.id
                    << "</td><td class=\"num\">" << branch.true_hits
                    << "</td><td class=\"num\">" << branch.false_hits
                    << "</td><td class=\"status-cell " << (branch.true_hits ? "covered" : "uncovered")
                    << "\">" << (branch.true_hits ? "Covered" : "Uncovered")
                    << "</td><td class=\"status-cell " << (branch.false_hits ? "covered" : "uncovered")
                    << "\">" << (branch.false_hits ? "Covered" : "Uncovered") << "</td></tr>";
            }
            out << "</tbody></table>";
        }
        out << "</section>";

        // TAB 4: TOGGLE (IEEE 1800 hierarchical signal names + bit index)
        out << "<section class=\"tab-panel\" id=\"tab-toggle\">";
        if (report.toggles.empty()) {
            out << "<p class=\"unavailable\">No signal-bit transitions were recorded.</p>";
        } else {
            out << "<table class=\"sortable-table\"><thead><tr>"
                << "<th class=\"sortable\">Signal</th>"
                << "<th class=\"sortable num\">Bit</th>"
                << "<th class=\"sortable num\">Toggle Hits</th>"
                << "<th class=\"status-cell\">Status</th></tr></thead><tbody>";
            for (const auto& toggle : report.toggles) {
                const std::string display_name = !toggle.signal_name.empty()
                    ? (toggle.signal_name + "[" + std::to_string(toggle.bit) + "]")
                    : ("<id:" + std::to_string(toggle.signal_id) + ">");
                out << "<tr class=\"filter-row\"><td class=\"source\">"
                    << html_escape(display_name)
                    << "</td><td class=\"num\">" << toggle.bit
                    << "</td><td class=\"num\">" << toggle.toggles
                    << "</td><td class=\"status-cell " << (toggle.toggles > 0 ? "covered" : "uncovered")
                    << "\">" << (toggle.toggles > 0 ? "Covered" : "Uncovered") << "</td></tr>";
            }
            out << "</tbody></table>";
        }
        out << "</section>";

        // TAB 5: ASSERTIONS
        out << "<section class=\"tab-panel\" id=\"tab-assertions\">";
        if (report.total_assertions == 0) {
            out << "<p class=\"unavailable\">No assertions were recorded for this run.</p>";
        } else {
            out << "<table class=\"sortable-table\"><thead><tr>"
                << "<th class=\"sortable\">Source</th><th class=\"sortable num\">Hits</th>"
                << "<th class=\"sortable num\">Pass</th><th class=\"sortable num\">Fail</th>"
                << "<th class=\"status-cell\">Status</th></tr></thead><tbody>";
            for (const auto& file : report.files) {
                for (const auto& [ln, m] : file.lines) {
                    if (m.assertion_hits == 0) continue;
                    out << "<tr class=\"filter-row\"><td>" << html_escape(file.path) << ':' << ln
                        << "</td><td class=\"num\">" << m.assertion_hits
                        << "</td><td class=\"num\">" << m.assertion_pass
                        << "</td><td class=\"num\">" << m.assertion_fail
                        << "</td><td class=\"status-cell " << (m.assertion_fail > 0 ? "uncovered" : "covered")
                        << "\">" << (m.assertion_fail > 0 ? "Fail" : "Pass") << "</td></tr>";
                }
            }
            out << "</tbody></table>";
        }
        out << "</section>";

        // TAB 6: COVERGROUP (TRUTHFUL N/D)
        out << "<section class=\"tab-panel\" id=\"tab-covergroup\">"
            << "<table><thead><tr><th>Covergroup / Coverpoint / Cross</th><th class=\"num\">Hits</th>"
            << "<th class=\"num\">Goal / At Least</th><th class=\"status-cell\">Status</th></tr></thead><tbody>"
            << "<tr class=\"group-row\"><td>▾ TYPE (not collected)</td><td class=\"num\">—</td>"
            << "<td class=\"num\">—</td><td class=\"status-cell na\">n/d</td></tr>"
            << "<tr><td>└─ Covergroup, coverpoint, cross, illegal/ignore/auto bins</td>"
            << "<td class=\"num\">—</td><td class=\"num\">—</td>"
            << "<td class=\"status-cell na\">Not collected</td></tr></tbody></table>"
            << "<div class=\"notice\">Functional coverage is unavailable for this run. DevSil currently records no "
            << "covergroup, coverpoint, cross, bin, goal, or threshold samples. This is <strong>not a zero-percent score</strong>; "
            << "the measurement is not implemented.</div></section>";

        // TAB 7: GUIDELINES & STANDARDS
        out << "<section class=\"tab-panel\" id=\"tab-guidelines\">"
            << "<table><thead><tr><th>Category</th><th>Guidance &amp; Authoritative Reference</th></tr></thead><tbody>"
            << "<tr><td><strong>IEEE 1800-2023 (SystemVerilog)</strong></td><td>Formal semantics for code execution, SVA assertions, covergroups, coverpoints, crosses, and scheduling regions.</td></tr>"
            << "<tr><td><strong>IEEE 1800.2-2020 (UVM)</strong></td><td>Standard component hierarchy, phasing, and reporting methodology.</td></tr>"
            << "<tr><td><strong>Accellera UCIS 1.0</strong></td><td>Unified Coverage Interoperability Standard model distinguishing measured zero from absent/uncollected metrics (planned in T-053).</td></tr>"
            << "<tr><td><strong>Coverage Closure Rule</strong></td><td>100% line/branch/toggle coverage does <strong>not</strong> imply verification completeness; sign-off requires reviewed assertions, functional coverage against the verification plan, justified waivers, and clean regressions.</td></tr>"
            << "<tr><td><strong>n/d vs 0%</strong></td><td><code>n/d</code> means no data was collected (disabled option or unimplemented metric). It must never be interpreted as <code>0%</code>.</td></tr>"
            << "</tbody></table></section>";

        out << "</div></main></div>";
    }

    out << "<footer><span>DevSil · Offline self-contained coverage browser</span><span>Generated "
        << html_escape(generated) << "</span></footer><script>"
        << "function switchTab(tab,file){"
        << "document.querySelectorAll('.doc-tab,.side-tab').forEach(b=>b.classList.toggle('active',b.dataset.tab===tab));"
        << "document.querySelectorAll('.tab-panel').forEach(p=>p.classList.toggle('active',p.id==='tab-'+tab));"
        << "document.querySelectorAll('.tree-node').forEach(n=>{const m=n.dataset.tab===tab&&(!file||n.dataset.file===file);n.classList.toggle('active',m);});"
        << "if(file){document.querySelectorAll('.file').forEach(f=>{f.hidden=f.dataset.file!==file;if(!f.hidden)f.open=true;});}"
        << "else if(tab==='statement'){document.querySelectorAll('.file').forEach(f=>f.hidden=false);}}"
        << "document.querySelectorAll('[data-tab]').forEach(el=>el.addEventListener('click',()=>switchTab(el.dataset.tab,el.dataset.file||'')));"
        << "const q=document.getElementById('coverage-search'),f=document.getElementById('coverage-filter');"
        << "function applyFilters(){if(!q||!f)return;const term=q.value.toLowerCase(),state=f.value;"
        << "document.querySelectorAll('.file').forEach(file=>{const name=file.querySelector('summary').textContent.toLowerCase();"
        << "let visible=false;file.querySelectorAll('.coverage-line').forEach(r=>{"
        << "const stateOk=state==='all'||r.dataset.state===state;"
        << "const match=stateOk&&(!term||name.includes(term)||r.textContent.toLowerCase().includes(term));"
        << "r.hidden=!match;if(match)visible=true;});file.hidden=!!term&&!name.includes(term)&&!visible;});"
        << "document.querySelectorAll('.filter-row').forEach(r=>{"
        << "const match=!term||r.textContent.toLowerCase().includes(term);r.hidden=!match;});}"
        << "if(q&&f){q.addEventListener('input',applyFilters);f.addEventListener('change',applyFilters);}"
        << "const be=document.getElementById('btn-expand'),bc=document.getElementById('btn-collapse');"
        << "if(be)be.addEventListener('click',()=>document.querySelectorAll('.file').forEach(d=>d.open=true));"
        << "if(bc)bc.addEventListener('click',()=>document.querySelectorAll('.file').forEach(d=>d.open=false));"
        << "document.querySelectorAll('th.sortable').forEach(th=>th.addEventListener('click',()=>{"
        << "const table=th.closest('table'),tbody=table.tBodies[0],idx=[...th.parentNode.children].indexOf(th);"
        << "const asc=th.dataset.dir!=='asc';th.dataset.dir=asc?'asc':'desc';"
        << "const rows=[...tbody.rows];rows.sort((a,b)=>{"
        << "const av=a.cells[idx].textContent.trim(),bv=b.cells[idx].textContent.trim();"
        << "const an=parseFloat(av),bn=parseFloat(bv);"
        << "const cmp=(!isNaN(an)&&!isNaN(bn))?an-bn:av.localeCompare(bv);return asc?cmp:-cmp;});"
        << "rows.forEach(r=>tbody.appendChild(r));}));"
        << "</script></body></html>";
    out.flush();
    return out.good();
}

bool write_ucis_xml(const CoverageReport& report,
                    const std::string& db_path,
                    const std::string& xml_path,
                    const std::string& tool_version) {
    std::ofstream out(xml_path);
    if (!out.is_open()) return false;

    out << "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n";
    out << "<UCIS xmlns:xsi=\"http://www.w3.org/2001/XMLSchema-instance\"\n"
        << "        xsi:noNamespaceSchemaLocation=\"ucis10.xsd\">\n";

    // Covergroup (placeholder - no coverage collected)
    out << "  <Covergroup id=\"-1\" name=\"DevSil_Coverage\">\n";
    out << "    <Comment>No covergroup instrumentation in MVP; functional coverage deferred</Comment>\n";
    out << "  </Covergroup>\n";

    // File list
    out << "  <FileSet id=\"-1\" name=\"CoverageFiles\">\n";
    for (const auto& file : report.files) {
        out << "    <File id=\"" << file.path << "\"/>\n";
    }
    out << "  </FileSet>\n";

    // Line coverage
    out << "  <CoverageData id=\"-1\" totalTarget=\"0\">\n";
    out << "    <LineCoverage>\n";
    for (const auto& file : report.files) {
        for (const auto& [line, metrics] : file.lines) {
            if (!metrics.instrumented) continue;
            out << "      <Line id=\"" << file.path << ":" << line << "\" "
                << "hits=\"" << metrics.hits << "\" status=\""
                << ((metrics.hits > 0) ? "covered" : "uncovered") << "\"/>\n";
        }
    }
    out << "    </LineCoverage>\n";

    // Assertion coverage
    out << "    <AssertionCoverage>\n";
    out << "      <TotalAssertions>" << report.total_assertions << "</TotalAssertions>\n";
    out << "      <Passed>" << report.assertion_pass << "</Passed>\n";
    out << "      <Failed>" << report.assertion_fail << "</Failed>\n";
    out << "    </AssertionCoverage>\n";

    // Toggle coverage
    out << "    <ToggleCoverage>\n";
    out << "      <TotalSignals>" << report.signals_toggled << "</TotalSignals>\n";
    out << "      <TotalToggles>" << report.total_toggles << "</TotalToggles>\n";
    for (const auto& toggle : report.toggles) {
        const int bit = toggle.bit;
        const uint64_t sig = toggle.signal_id;
        out << "      <Toggle id=\"" << toggle.signal_name << "[" << bit << "]\" "
            << "signal_id=\"" << sig << "\" toggles=\"" << toggle.toggles << "\"/>\n";
    }
    out << "    </ToggleCoverage>\n";

    // Metadata
    out << "    <Metadata>\n";
    out << "      <Tool>DevSil " << tool_version << "</Tool>\n";
    out << "      <DatabaseSource>" << db_path << "</DatabaseSource>\n";
    out << "      <ExportTime>" << generation_time_utc() << "</ExportTime>\n";
    out << "    </Metadata>\n";

    out << "  </CoverageData>\n";
    out << "</UCIS>\n";

    out.flush();
    return out.good();
}

}  // namespace cli
}  // namespace devsil
