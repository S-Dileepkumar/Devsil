#pragma once
// src/lint/sv_linter.h — SystemVerilog Linter & Auto-Correction Safety Framework
// IEEE 1800-2017 conformance rules, risk classification (Level 1/2/3),
// dry-run diff preview, .sv.bak backup, and undo history.

#include <string>
#include <vector>

namespace devsil {
namespace lint {

enum class RiskLevel { Level1Safe = 1, Level2Medium = 2, Level3Risky = 3 };
enum class LintSeverity { Info, Warning, Error };

struct LintDiagnostic {
    std::string rule_id;
    LintSeverity severity = LintSeverity::Warning;
    RiskLevel risk = RiskLevel::Level1Safe;
    int line = 0;
    std::string message;
    bool auto_fixable = false;
    std::string suggested_fix;
};

struct LintReport {
    std::string file_path;
    std::vector<LintDiagnostic> diagnostics;
    std::string to_json() const;
};

struct FixResult {
    bool applied = false;
    std::string backup_path;
    std::string diff_preview;
    int fixes_applied = 0;
};

LintReport lint_file(const std::string& sv_path);
std::string preview_fixes(const std::string& sv_path);
FixResult apply_fixes_with_backup(const std::string& sv_path, bool allow_level2 = false);
bool undo_last_fix(const std::string& sv_path);

}  // namespace lint
}  // namespace devsil
