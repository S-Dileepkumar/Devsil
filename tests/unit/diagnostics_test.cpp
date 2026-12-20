// T-016 — Unified diagnostics unit tests (MISSION_T-016).
// Covers: severity funnel, promotion (--Werror-<code>), suppression
// (--Wno-<code>), exit-code contract (0/1/2), fatal dominance, ordering
// determinism, and all three report formats.

#include "../../src/core/diagnostics.h"

#include <gtest/gtest.h>
#include <sstream>
#include <string>
#include <vector>

using namespace devsil::ir;

namespace {

Diagnostic make_diag(Diagnostic::Severity sev, const std::string& code,
                     const std::string& file = "t.sv", uint32_t line = 1,
                     uint32_t col = 1) {
    Diagnostic d;
    d.severity = sev;
    d.code = code;
    d.loc = {file, line, col};
    d.message = "test message";
    return d;
}

}  // namespace

// --- Sink emission ----------------------------------------------------------

TEST(DiagnosticsSink, EmitFunnelAppendsInOrder) {
    std::vector<Diagnostic> out;
    DiagnosticSink sink{&out};
    sink.info("DSV-FRONT", {"t.sv", 1, 1}, "note one");
    sink.warning("DSV-3001", {"t.sv", 2, 1}, "unused signal");
    sink.error("DSV-1001", {"t.sv", 3, 1}, "unmatched begin");
    sink.fatal("DSIM-9001", {"t.sv", 4, 1}, "delta overflow");

    ASSERT_EQ(out.size(), 4u);
    EXPECT_EQ(out[0].severity, Diagnostic::Severity::Info);
    EXPECT_EQ(out[1].severity, Diagnostic::Severity::Warning);
    EXPECT_EQ(out[2].severity, Diagnostic::Severity::Error);
    EXPECT_EQ(out[3].severity, Diagnostic::Severity::Fatal);
    EXPECT_EQ(out[3].code, "DSIM-9001");
}

TEST(DiagnosticsSink, ExitCodeContract) {
    DiagnosticSink pass;
    pass.info("DSV-FRONT", {}, "note");
    pass.warning("DSV-3001", {}, "warn");
    EXPECT_EQ(pass.exit_code(), DiagExitCode::Pass);

    DiagnosticSink err;
    err.error("DSV-1001", {}, "error");
    EXPECT_EQ(err.exit_code(), DiagExitCode::Error);

    DiagnosticSink fat;
    fat.fatal("DSIM-9001", {}, "fatal");
    EXPECT_EQ(fat.exit_code(), DiagExitCode::Fatal);

    // Fatal dominates even when errors also exist.
    DiagnosticSink both;
    both.error("DSV-1001", {}, "error");
    both.fatal("DSIM-9001", {}, "fatal");
    EXPECT_EQ(both.exit_code(), DiagExitCode::Fatal);
}

TEST(DiagnosticsSink, AbsorbMovesBatch) {
    DiagnosticSink sink;
    std::vector<Diagnostic> batch;
    batch.push_back(make_diag(Diagnostic::Severity::Warning, "DSV-3001"));
    sink.absorb(std::move(batch));
    ASSERT_EQ(sink.diagnostics().size(), 1u);
    EXPECT_EQ(sink.diagnostics()[0].code, "DSV-3001");
}

// --- Reporter: promotion / suppression / exit codes --------------------------

TEST(DiagnosticsReporter, PromotionTurnsWarningIntoError) {
    ReporterOptions opts;
    opts.promoted.insert({"DSV-3001", true});

    std::vector<Diagnostic> diags;
    diags.push_back(make_diag(Diagnostic::Severity::Warning, "DSV-3001"));

    std::ostringstream out;
    const auto code = report_diagnostics(diags, opts, out);
    EXPECT_EQ(code, DiagExitCode::Error);  // promoted warning now exits 1
    // Promoted severity must print as "error", not "warning".
    EXPECT_NE(out.str().find("error: [DSV-3001]"), std::string::npos);
}

TEST(DiagnosticsReporter, SuppressionHidesWarningButNeverError) {
    ReporterOptions opts;
    opts.suppressed.insert("DSV-3001");

    std::vector<Diagnostic> diags;
    diags.push_back(make_diag(Diagnostic::Severity::Warning, "DSV-3001"));
    diags.push_back(make_diag(Diagnostic::Severity::Error, "DSV-3001"));

    std::ostringstream out;
    const auto code = report_diagnostics(diags, opts, out);
    // The Error instance survives suppression (IEEE violations must print).
    EXPECT_EQ(code, DiagExitCode::Error);
    EXPECT_NE(out.str().find("error: [DSV-3001]"), std::string::npos);
    EXPECT_EQ(out.str().find("warning: [DSV-3001]"), std::string::npos);
}

TEST(DiagnosticsReporter, DeterministicOrderingFatalFirst) {
    std::vector<Diagnostic> diags;
    diags.push_back(make_diag(Diagnostic::Severity::Info, "DSV-FRONT",
                              "t.sv", 10, 1));
    diags.push_back(make_diag(Diagnostic::Severity::Fatal, "DSIM-9001",
                              "t.sv", 40, 1));
    diags.push_back(make_diag(Diagnostic::Severity::Warning, "DSV-3001",
                              "t.sv", 20, 1));
    diags.push_back(make_diag(Diagnostic::Severity::Error, "DSV-1001",
                              "t.sv", 30, 1));

    std::ostringstream out;
    (void)report_diagnostics(diags, ReporterOptions{}, out);

    const auto f = out.str().find("fatal: [DSIM-9001]");
    const auto e = out.str().find("error: [DSV-1001]");
    const auto w = out.str().find("warning: [DSV-3001]");
    const auto i = out.str().find("note: [DSV-FRONT]");
    ASSERT_NE(f, std::string::npos);
    ASSERT_NE(e, std::string::npos);
    ASSERT_NE(w, std::string::npos);
    ASSERT_NE(i, std::string::npos);
    EXPECT_LT(f, e);
    EXPECT_LT(e, w);
    EXPECT_LT(w, i);
}

// --- Reporter: formats -------------------------------------------------------

TEST(DiagnosticsReporter, GccFormatCarriesLocationAndFixHint) {
    std::vector<Diagnostic> diags;
    Diagnostic d = make_diag(Diagnostic::Severity::Error, "DSV-1001", "a.sv", 42, 8);
    d.message = "unmatched begin";
    d.fix_hint = "add matching end";
    d.ieee_clause = 8;  // §6.8
    diags.push_back(d);

    std::ostringstream out;
    (void)report_diagnostics(diags, ReporterOptions{}, out);
    EXPECT_NE(out.str().find("a.sv:42:8: error: [DSV-1001] unmatched begin"),
              std::string::npos);
    EXPECT_NE(out.str().find("[IEEE 1800-2017 §8]"), std::string::npos);
    EXPECT_NE(out.str().find("(fix: add matching end)"), std::string::npos);
}

TEST(DiagnosticsReporter, MsvcFormatUsesParenStyle) {
    std::vector<Diagnostic> diags;
    diags.push_back(make_diag(Diagnostic::Severity::Warning, "DSV-3001", "b.sv", 7, 3));

    ReporterOptions opts;
    opts.format = DiagFormat::Msvc;
    std::ostringstream out;
    (void)report_diagnostics(diags, opts, out);
    EXPECT_NE(out.str().find("b.sv(7,3): warning DSV-3001:"), std::string::npos);
}

TEST(DiagnosticsReporter, JsonFormatProducesParsableFields) {
    std::vector<Diagnostic> diags;
    Diagnostic d = make_diag(Diagnostic::Severity::Fatal, "DSIM-9001", "c.sv", 9, 2);
    d.message = "delta overflow";
    diags.push_back(d);

    ReporterOptions opts;
    opts.format = DiagFormat::Json;
    std::ostringstream out;
    const auto code = report_diagnostics(diags, opts, out);
    EXPECT_EQ(code, DiagExitCode::Fatal);
    const auto s = out.str();
    EXPECT_NE(s.find("\"severity\": \"fatal\""), std::string::npos);
    EXPECT_NE(s.find("\"code\": \"DSIM-9001\""), std::string::npos);
    EXPECT_NE(s.find("\"line\": 9"), std::string::npos);
}

TEST(DiagnosticsReporter, EmptyDiagnosticsExitsPass) {
    std::ostringstream out;
    const auto code = report_diagnostics({}, ReporterOptions{}, out);
    EXPECT_EQ(code, DiagExitCode::Pass);
    EXPECT_TRUE(out.str().empty());
}
