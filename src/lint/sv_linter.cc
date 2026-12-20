// src/lint/sv_linter.cc — SystemVerilog Linter & Auto-Correction Safety implementation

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

LintReport lint_file(const std::string& sv_path) {
    LintReport report;
    report.file_path = sv_path;
    std::ifstream in(sv_path);
    if (!in.is_open()) return report;

    std::vector<std::string> lines;
    std::string line;
    int module_count = 0;
    int endmodule_count = 0;

    for (int ln = 1; std::getline(in, line); ++ln) {
        lines.push_back(line);
        if (line.find("module ") != std::string::npos &&
            line.find("endmodule") == std::string::npos) {
            ++module_count;
        }
        if (line.find("endmodule") != std::string::npos) {
            ++endmodule_count;
        }
        if (line.find("$random") != std::string::npos) {
            LintDiagnostic d;
            d.rule_id = "SV4001";
            d.severity = LintSeverity::Warning;
            d.risk = RiskLevel::Level3Risky;
            d.line = ln;
            d.message = "Non-synthesizable $random call";
            d.auto_fixable = false;
            report.diagnostics.push_back(d);
        }
        if (line.find("always_ff") != std::string::npos && line.find(" = ") != std::string::npos &&
            line.find(" <= ") == std::string::npos) {
            LintDiagnostic d;
            d.rule_id = "SV5001";
            d.severity = LintSeverity::Warning;
            d.risk = RiskLevel::Level2Medium;
            d.line = ln;
            d.message = "Blocking assignment inside always_ff; prefer non-blocking '<='";
            d.auto_fixable = false;
            report.diagnostics.push_back(d);
        }
        if (line.find("always_latch") != std::string::npos) {
            LintDiagnostic d;
            d.rule_id = "SV6001";
            d.severity = LintSeverity::Info;
            d.risk = RiskLevel::Level1Safe;
            d.line = ln;
            d.message = "Explicit latch block detected (review CDC/timing intent)";
            d.auto_fixable = false;
            report.diagnostics.push_back(d);
        }
        if (line.find("`timescale") == std::string::npos && ln == 1 &&
            line.find("module ") != std::string::npos) {
            LintDiagnostic d;
            d.rule_id = "SV2001";
            d.severity = LintSeverity::Info;
            d.risk = RiskLevel::Level2Medium;
            d.line = 1;
            d.message = "Missing `timescale directive";
            d.auto_fixable = true;
            d.suggested_fix = "`timescale 1ns/1ps";
            report.diagnostics.push_back(d);
        }
    }

    if (module_count > endmodule_count) {
        LintDiagnostic d;
        d.rule_id = "SV1001";
        d.severity = LintSeverity::Error;
        d.risk = RiskLevel::Level1Safe;
        d.line = static_cast<int>(lines.size());
        d.message = "Missing endmodule";
        d.auto_fixable = true;
        d.suggested_fix = "endmodule";
        report.diagnostics.push_back(d);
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
