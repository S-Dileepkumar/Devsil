// src/lint/sv_linter.cc — SystemVerilog Linter & Auto-Correction Safety (15 IEEE/synthesis rules)

#include "sv_linter.h"

#include <filesystem>
#include <fstream>
#include <sstream>

namespace devsil {
namespace lint {

std::string LintReport::to_json() const {
    std::ostringstream oss;
    oss << "{\"file\":\"" << file_path << "\",\"diagnostics\":[";
    for (size_t i = 0; i < diagnostics.size(); ++i) {
        const auto& d = diagnostics[i];
        if (i > 0) oss << ',';
        oss << "{\"rule_id\":\"" << d.rule_id << "\",\"line\":" << d.line
            << ",\"risk\":" << static_cast<int>(d.risk)
            << ",\"message\":\"" << d.message << "\"}";
    }
    oss << "]}";
    return oss.str();
}

static void add_diag(LintReport& report, const char* id, LintSeverity sev,
                     RiskLevel risk, int line, const char* msg,
                     bool fixable = false, const char* fix = "") {
    LintDiagnostic d;
    d.rule_id = id;
    d.severity = sev;
    d.risk = risk;
    d.line = line;
    d.message = msg;
    d.auto_fixable = fixable;
    d.suggested_fix = fix;
    report.diagnostics.push_back(std::move(d));
}

LintReport lint_file(const std::string& sv_path) {
    LintReport report;
    report.file_path = sv_path;
    std::ifstream in(sv_path);
    if (!in.is_open()) return report;

    std::vector<std::string> lines;
    std::string line;
    int module_count = 0;
    int endmodule_count = 0;
    int begin_count = 0;
    int end_count = 0;
    int iface_count = 0;
    int endiface_count = 0;
    bool has_timescale = false;
    bool in_always_ff = false;
    bool in_always_comb = false;

    for (int ln = 1; std::getline(in, line); ++ln) {
        lines.push_back(line);
        if (line.find("`timescale") != std::string::npos) has_timescale = true;
        if (line.find("module ") != std::string::npos &&
            line.find("endmodule") == std::string::npos) ++module_count;
        if (line.find("endmodule") != std::string::npos) ++endmodule_count;
        if (line.find("interface ") != std::string::npos &&
            line.find("endinterface") == std::string::npos) ++iface_count;
        if (line.find("endinterface") != std::string::npos) ++endiface_count;
        if (line.find("begin") != std::string::npos) ++begin_count;
        if (line.find("end") != std::string::npos &&
            line.find("endmodule") == std::string::npos &&
            line.find("endinterface") == std::string::npos &&
            line.find("endcase") == std::string::npos &&
            line.find("endclass") == std::string::npos &&
            line.find("endpackage") == std::string::npos &&
            line.find("endfunction") == std::string::npos &&
            line.find("endtask") == std::string::npos) ++end_count;

        if (line.find("always_ff") != std::string::npos) { in_always_ff = true; in_always_comb = false; }
        if (line.find("always_comb") != std::string::npos) { in_always_comb = true; in_always_ff = false; }

        if (line.find("`timescale") == std::string::npos && ln == 1 &&
            line.find("module ") != std::string::npos) {
            add_diag(report, "SV2001", LintSeverity::Info, RiskLevel::Level2Medium,
                     1, "Missing `timescale directive", true, "`timescale 1ns/1ps");
        }
        if (line.find("$random") != std::string::npos) {
            add_diag(report, "SV4001", LintSeverity::Warning, RiskLevel::Level3Risky,
                     ln, "Non-synthesizable $random call");
        }
        if (line.find("$stop") != std::string::npos || line.find("$finish") != std::string::npos) {
            add_diag(report, "SV4002", LintSeverity::Info, RiskLevel::Level1Safe,
                     ln, "Simulation control task ($stop/$finish) in RTL source");
        }
        if (line.find("initial ") != std::string::npos && line.find("tb") == std::string::npos) {
            add_diag(report, "SV4003", LintSeverity::Info, RiskLevel::Level2Medium,
                     ln, "initial block detected (verify synthesizability intent)");
        }
        if (line.find("always_ff") != std::string::npos && line.find(" = ") != std::string::npos &&
            line.find(" <= ") == std::string::npos) {
            add_diag(report, "SV5001", LintSeverity::Warning, RiskLevel::Level2Medium,
                     ln, "Blocking assignment inside always_ff; prefer non-blocking '<='");
        }
        if (in_always_comb && line.find(" <= ") != std::string::npos) {
            add_diag(report, "SV5002", LintSeverity::Warning, RiskLevel::Level2Medium,
                     ln, "Non-blocking assignment '<=' inside always_comb; prefer '='");
        }
        if (line.find("always_latch") != std::string::npos) {
            add_diag(report, "SV6001", LintSeverity::Info, RiskLevel::Level1Safe,
                     ln, "Explicit latch block detected (review CDC/timing intent)");
        }
        if (line.find("casex") != std::string::npos) {
            add_diag(report, "SV6002", LintSeverity::Warning, RiskLevel::Level2Medium,
                     ln, "casex can mask X propagation; prefer casez or case");
        }
        if (line.find("defparam") != std::string::npos) {
            add_diag(report, "SV3001", LintSeverity::Warning, RiskLevel::Level2Medium,
                     ln, "defparam is deprecated in IEEE 1800; use parameter overrides");
        }
        if (line.find("wire ") != std::string::npos && line.find(";") != std::string::npos &&
            line.find("assign") == std::string::npos && line.find("=") == std::string::npos) {
            add_diag(report, "SV3002", LintSeverity::Info, RiskLevel::Level1Safe,
                     ln, "Net declared without inline driver (verify connectivity)");
        }
        if (line.find("always @(*)") != std::string::npos || line.find("always @*") != std::string::npos) {
            add_diag(report, "SV7001", LintSeverity::Info, RiskLevel::Level1Safe,
                     ln, "Prefer SystemVerilog always_comb over legacy always @*");
        }
        if (line.find("always @(posedge") != std::string::npos && line.find("always_ff") == std::string::npos) {
            add_diag(report, "SV7002", LintSeverity::Info, RiskLevel::Level1Safe,
                     ln, "Prefer SystemVerilog always_ff over legacy always @(posedge ...)");
        }
        if (line.find("`default_nettype") == std::string::npos && ln == 1 && !has_timescale &&
            line.find("module ") != std::string::npos) {
            add_diag(report, "SV2002", LintSeverity::Info, RiskLevel::Level1Safe,
                     1, "Consider adding `default_nettype none to catch implicit wires");
        }
        // Verilator 5.x-aligned checks (5.022–5.042)
        if ((line.find("if (") != std::string::npos || line.find("if(") != std::string::npos) &&
            line.find(" = ") != std::string::npos &&
            line.find(" == ") == std::string::npos &&
            line.find(" != ") == std::string::npos &&
            line.find(" <= ") == std::string::npos &&
            line.find(" >= ") == std::string::npos) {
            add_diag(report, "SV8001", LintSeverity::Warning, RiskLevel::Level2Medium,
                     ln, "ASSIGNEQEXPR: assignment '=' inside condition expression; did you mean '=='?");
        }
        if (line.find("specify") != std::string::npos && line.find("endspecify") == std::string::npos) {
            add_diag(report, "SV8002", LintSeverity::Warning, RiskLevel::Level2Medium,
                     ln, "SPECIFYIGN: timing specify block ignored during RTL simulation");
        }
        if (line.find("{0{") != std::string::npos) {
            add_diag(report, "SV8003", LintSeverity::Warning, RiskLevel::Level2Medium,
                     ln, "ZEROREPL: zero replication count in concatenation");
        }
        if (line.find("always @* ;") != std::string::npos || line.find("always @(*);") != std::string::npos) {
            add_diag(report, "SV8004", LintSeverity::Warning, RiskLevel::Level1Safe,
                     ln, "ALWNEVER: empty always @* block will never execute");
        }
        if (line.find("covergroup ") != std::string::npos) {
            add_diag(report, "SV8005", LintSeverity::Info, RiskLevel::Level1Safe,
                     ln, "COVERIGN: covergroup detected (use --coverage-max-bins / runtime registry)");
        }
        if (in_always_ff && line.find("end") != std::string::npos) in_always_ff = false;
        if (in_always_comb && line.find("end") != std::string::npos) in_always_comb = false;
    }

    if (module_count > endmodule_count) {
        add_diag(report, "SV1001", LintSeverity::Error, RiskLevel::Level1Safe,
                 static_cast<int>(lines.size()), "Missing endmodule", true, "endmodule");
    }
    if (iface_count > endiface_count) {
        add_diag(report, "SV1002", LintSeverity::Error, RiskLevel::Level1Safe,
                 static_cast<int>(lines.size()), "Missing endinterface", true, "endinterface");
    }
    if (begin_count > end_count) {
        add_diag(report, "SV1003", LintSeverity::Warning, RiskLevel::Level2Medium,
                 static_cast<int>(lines.size()), "Unbalanced begin/end block count");
    }

    return report;
}

std::string preview_fixes(const std::string& sv_path) {
    LintReport rep = lint_file(sv_path);
    std::ostringstream diff;
    for (const auto& d : rep.diagnostics) {
        if (d.auto_fixable) {
            diff << "--- " << sv_path << "\n+++ " << sv_path << "\n@@ line "
                 << d.line << " (" << d.rule_id << ") @@\n+" << d.suggested_fix << "\n";
        }
    }
    return diff.str();
}

FixResult apply_fixes_with_backup(const std::string& sv_path, bool allow_level2) {
    FixResult res;
    res.diff_preview = preview_fixes(sv_path);
    LintReport rep = lint_file(sv_path);

    std::vector<LintDiagnostic> to_apply;
    for (const auto& d : rep.diagnostics) {
        if (!d.auto_fixable) continue;
        if (d.risk == RiskLevel::Level1Safe ||
            (allow_level2 && d.risk == RiskLevel::Level2Medium)) {
            to_apply.push_back(d);
        }
    }
    if (to_apply.empty()) return res;

    res.backup_path = sv_path + ".bak";
    std::filesystem::copy_file(
        sv_path, res.backup_path, std::filesystem::copy_options::overwrite_existing);

    std::ifstream in(sv_path);
    std::ostringstream content;
    content << in.rdbuf();
    std::string text = content.str();
    in.close();

    for (const auto& d : to_apply) {
        if (d.rule_id == "SV1001") {
            if (!text.empty() && text.back() != '\n') text.push_back('\n');
            text += "endmodule\n";
            ++res.fixes_applied;
        } else if (d.rule_id == "SV1002") {
            if (!text.empty() && text.back() != '\n') text.push_back('\n');
            text += "endinterface\n";
            ++res.fixes_applied;
        } else if (d.rule_id == "SV2001") {
            text = "`timescale 1ns/1ps\n" + text;
            ++res.fixes_applied;
        }
    }

    std::ofstream out(sv_path, std::ios::trunc);
    out << text;
    res.applied = (res.fixes_applied > 0);
    return res;
}

bool undo_last_fix(const std::string& sv_path) {
    const std::string bak = sv_path + ".bak";
    if (!std::filesystem::exists(bak)) return false;
    std::filesystem::copy_file(
        bak, sv_path, std::filesystem::copy_options::overwrite_existing);
    std::filesystem::remove(bak);
    return true;
}

}  // namespace lint
}  // namespace devsil
