// T-016 — Final diagnostics reporter (the only printer).
// Called by: src/main.cpp after every pipeline stage has emitted.
// Reads: ir::Diagnostic vector; honors ReporterOptions promotion/suppression.
// Writes: formatted text to `out`; returns contractual exit code.

#include "diagnostics.h"

#include <iostream>
#include <sstream>

namespace devsil {
namespace ir {

namespace {

const char* severity_word(Diagnostic::Severity s) {
    switch (s) {
        case Diagnostic::Severity::Fatal:   return "fatal";
        case Diagnostic::Severity::Error:   return "error";
        case Diagnostic::Severity::Warning: return "warning";
        case Diagnostic::Severity::Info:    return "note";
    }
    return "note";
}

// Effective severity after --Werror-<code> promotion (Warning -> Error only).
Diagnostic::Severity effective_severity(const Diagnostic& d,
                                        const ReporterOptions& opts) {
    if (d.severity == Diagnostic::Severity::Warning &&
        opts.promoted.count(d.code)) {
        return Diagnostic::Severity::Error;
    }
    return d.severity;
}

bool is_hidden(const Diagnostic& d, const ReporterOptions& opts) {
    const auto eff = effective_severity(d, opts);
    // Suppression hides Info/Warning only; Error/Fatal always print.
    if (eff != Diagnostic::Severity::Info &&
        eff != Diagnostic::Severity::Warning) {
        return false;
    }
    return opts.suppressed.count(d.code) > 0;
}

std::string gcc_line(const Diagnostic& d, Diagnostic::Severity eff) {
    std::ostringstream oss;
    oss << d.loc.file << ':' << d.loc.line << ':' << d.loc.col << ": "
        << severity_word(eff) << ": [" << d.code << "] " << d.message;
    if (d.ieee_clause != 0) oss << " [IEEE 1800-2017 §" << d.ieee_clause << "]";
    if (!d.fix_hint.empty()) oss << " (fix: " << d.fix_hint << ")";
    return oss.str();
}

std::string msvc_line(const Diagnostic& d, Diagnostic::Severity eff) {
    std::ostringstream oss;
    oss << d.loc.file << '(' << d.loc.line << ',' << d.loc.col << "): "
        << severity_word(eff) << ' ' << d.code << ": " << d.message;
    if (!d.fix_hint.empty()) oss << " (fix: " << d.fix_hint << ")";
    return oss.str();
}

std::string json_line(const Diagnostic& d, Diagnostic::Severity eff) {
    std::ostringstream oss;
    auto esc = [](const std::string& s) {
        std::string r;
        for (char c : s) {
            if (c == '"' || c == '\\') r += '\\';
            r += c;
        }
        return r;
    };
    oss << "    {\"severity\": \"" << severity_word(eff)
        << "\", \"code\": \"" << esc(d.code)
        << "\", \"file\": \"" << esc(d.loc.file)
        << "\", \"line\": " << d.loc.line
        << ", \"col\": " << d.loc.col
        << ", \"message\": \"" << esc(d.message) << "\"";
    if (!d.fix_hint.empty()) oss << ", \"fix_hint\": \"" << esc(d.fix_hint) << "\"";
    if (d.ieee_clause != 0) oss << ", \"ieee_clause\": " << d.ieee_clause;
    oss << "}";
    return oss.str();
}

}  // namespace

DiagExitCode report_diagnostics(const std::vector<Diagnostic>& diags,
                                const ReporterOptions& opts, std::ostream& out) {
    // Fatal first, then Error, Warning, Info — deterministic ordering so
    // multi-seed regressions produce byte-identical reports.
    std::vector<const Diagnostic*> ordered;
    ordered.reserve(diags.size());
    for (const auto& d : diags) {
        if (!is_hidden(d, opts)) ordered.push_back(&d);
    }
    std::stable_sort(ordered.begin(), ordered.end(),
                     [](const Diagnostic* a, const Diagnostic* b) {
                         return is_worse(a->severity, b->severity);
                     });

    if (opts.format == DiagFormat::Json && !ordered.empty()) {
        out << "{\n  \"diagnostics\": [\n";
        for (size_t i = 0; i < ordered.size(); ++i) {
            out << json_line(*ordered[i],
                             effective_severity(*ordered[i], opts));
            if (i + 1 < ordered.size()) out << ',';
            out << '\n';
        }
        out << "  ]\n}\n";
    } else {
        for (const auto* d : ordered) {
            const auto eff = effective_severity(*d, opts);
            out << (opts.format == DiagFormat::Msvc ? msvc_line(*d, eff)
                                                    : gcc_line(*d, eff))
                << '\n';
        }
    }

    // Exit-code roll-up over EFFECTIVE severities (a promoted warning counts).
    bool any_fatal = false;
    bool any_error = false;
    for (const auto* d : ordered) {
        const auto eff = effective_severity(*d, opts);
        if (eff == Diagnostic::Severity::Fatal) any_fatal = true;
        if (eff == Diagnostic::Severity::Error) any_error = true;
    }
    if (any_fatal) return DiagExitCode::Fatal;
    if (any_error) return DiagExitCode::Error;
    return DiagExitCode::Pass;
}

}  // namespace ir
}  // namespace devsil
