#pragma once
// T-016 — Unified diagnostics funnel (MISSION_T-016).
//
// One sink; one reporter; stable codes. Every stage (Slang mapping, lint,
// backend, runtime, UVM bridge) emits through DiagnosticSink into
// ir::CompileUnit::diagnostics. Only the final reporter in main.cpp prints,
// honoring --Werror-<code> / --Wno-<code> / --diag-format.
//
// Severity semantics (normative, Verilator-modeled behavior; no Verilator code):
//   Info    -> pass through, exit 0
//   Warning -> pass through, exit 0 (promotable to Error via --Werror-<code>)
//   Error   -> stop before simulation, exit 1
//   Fatal   -> abort immediately, exit 2 (internal invariant / hard resource limit)
//
// Called by: src/frontend/slang_adapter.cc, src/runtime/native_engine.cc,
//            src/runtime/verilator_engine.cc, src/main.cpp, lint (T-012), DPI (T-017)
// Reads:  ir::Diagnostic, ir::SourceLocation (src/core/ir.h)
// Writes: ir::CompileUnit::diagnostics via the sink's target vector
//
// Codes: DSV- (SystemVerilog), DVL- (Verilog-1364), DDPI- (DPI boundary),
//        DSIM- (runtime), DUVM- (UVM), DBCK- (backend/toolchain), DLNT- (lint)

#include "ir.h"

#include <algorithm>
#include <iostream>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace devsil {
namespace ir {

// Severity ordering helper: Fatal > Error > Warning > Info.
inline bool is_worse(Diagnostic::Severity a, Diagnostic::Severity b) {
    static constexpr int kRank[] = {2, 1, 0, 3};  // Error, Warning, Info, Fatal
    return kRank[static_cast<int>(a)] > kRank[static_cast<int>(b)];
}

// Exit-code contract for the final reporter (see mission T-016).
enum class DiagExitCode : int {
    Pass  = 0,  // no errors/fatals (warnings allowed)
    Error = 1,  // at least one Error
    Fatal = 2,  // at least one Fatal (Fatal dominates)
};

// Output formats for the final reporter.
enum class DiagFormat { Gcc, Json, Msvc, Sarif };

class DiagnosticSink {
public:
    // RAII: binds to a CompileUnit's diagnostics vector (default: own vector).
    explicit DiagnosticSink(std::vector<Diagnostic>* target = nullptr)
        : target_(target ? target : &owned_) {}

    DiagnosticSink(const DiagnosticSink&) = delete;
    DiagnosticSink& operator=(const DiagnosticSink&) = delete;

    // --- Emission API -----------------------------------------------------
    // Single funnel entry: emit(severity, code, loc, message, fix_hint, clause)
    void emit(Diagnostic::Severity severity, std::string_view code,
              const SourceLocation& loc, std::string_view message,
              std::string_view fix_hint = {}, uint32_t ieee_clause = 0) {
        Diagnostic d;
        d.severity = severity;
        d.loc = loc;
        d.message = std::string(message);
        d.code = std::string(code);
        d.fix_hint = std::string(fix_hint);
        d.ieee_clause = ieee_clause;
        target_->push_back(std::move(d));
    }

    void info(std::string_view code, const SourceLocation& loc,
              std::string_view message, std::string_view fix_hint = {},
              uint32_t ieee_clause = 0) {
        emit(Diagnostic::Severity::Info, code, loc, message, fix_hint, ieee_clause);
    }

    void warning(std::string_view code, const SourceLocation& loc,
                 std::string_view message, std::string_view fix_hint = {},
                 uint32_t ieee_clause = 0) {
        emit(Diagnostic::Severity::Warning, code, loc, message, fix_hint, ieee_clause);
    }

    void error(std::string_view code, const SourceLocation& loc,
               std::string_view message, std::string_view fix_hint = {},
               uint32_t ieee_clause = 0) {
        emit(Diagnostic::Severity::Error, code, loc, message, fix_hint, ieee_clause);
    }

    void fatal(std::string_view code, const SourceLocation& loc,
               std::string_view message, std::string_view fix_hint = {},
               uint32_t ieee_clause = 0) {
        emit(Diagnostic::Severity::Fatal, code, loc, message, fix_hint, ieee_clause);
    }

    // --- Batch import (stage hand-off, e.g. Slang mapping) -----------------
    void absorb(std::vector<Diagnostic> diags) {
        target_->insert(target_->end(),
                        std::make_move_iterator(diags.begin()),
                        std::make_move_iterator(diags.end()));
    }

    // --- Policy: promotion and suppression ---------------------------------
    // --Werror-<code>: promote matching Warning -> Error at emission time.
    void promote_warnings_to_error(std::string_view code) {
        promoted_.emplace(std::string(code));
    }

    // --Wno-<code>: drop matching Info/Warning at emission time (never
    // drops Error/Fatal — IEEE violations and invariants must survive).
    void suppress(std::string_view code) {
        suppressed_.insert(std::string(code));
    }

    // --- Queries ------------------------------------------------------------
    const std::vector<Diagnostic>& diagnostics() const { return *target_; }

    bool has_fatal() const {
        return std::any_of(target_->begin(), target_->end(), [](const Diagnostic& d) {
            return d.severity == Diagnostic::Severity::Fatal;
        });
    }

    bool has_error() const {
        return std::any_of(target_->begin(), target_->end(), [](const Diagnostic& d) {
            return d.severity == Diagnostic::Severity::Error ||
                   d.severity == Diagnostic::Severity::Fatal;
        });
    }

    // Contractual exit code: Fatal dominates Error dominates Pass.
    DiagExitCode exit_code() const {
        if (has_fatal()) return DiagExitCode::Fatal;
        if (has_error()) return DiagExitCode::Error;
        return DiagExitCode::Pass;
    }

    // Severity roll-up after suppression/promotion (used by the reporter).
    size_t count(Diagnostic::Severity s) const {
        return static_cast<size_t>(std::count_if(
            target_->begin(), target_->end(),
            [s](const Diagnostic& d) { return d.severity == s; }));
    }

private:
    std::vector<Diagnostic> owned_;                       // used when no target bound
    std::vector<Diagnostic>* target_;                     // never null
    std::unordered_set<std::string> promoted_;
    std::unordered_set<std::string> suppressed_;
};

// ---------------------------------------------------------------------------
// Final reporter — the ONLY component that prints diagnostics. Formats:
//   Gcc:  file:line:col: severity: [CODE] message [IEEE 1800-2017 §N] (fix)
//   Msvc: file(line,col): severity CODE: message
//   Json: {"diagnostics":[{severity,code,file,line,col,message,fix_hint,ieee_clause}]}
// Suppression map (--Wno-<code>) is applied at print time for Info/Warning;
// promotion map (--Werror-<code>) re-seats Warning as Error.
// ---------------------------------------------------------------------------
struct ReporterOptions {
    DiagFormat format = DiagFormat::Gcc;
    std::unordered_map<std::string, bool> promoted;   // code -> promoted to Error
    std::unordered_set<std::string> suppressed;       // code -> hidden
};

// Returns the exit code the process should use after printing.
DiagExitCode report_diagnostics(const std::vector<Diagnostic>& diags,
                                const ReporterOptions& opts,
                                std::ostream& out = std::cerr);

}  // namespace ir
}  // namespace devsil
