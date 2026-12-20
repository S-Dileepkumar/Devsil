# Mission T-016 — Unified Diagnostics: Warning / Error / Fatal Severities

Purpose: mission record per MISSION_TEMPLATE.md for T-016 (§15 of the EDA project document).

- **Objective:** Build a unified, IEEE-referenced diagnostics system across all DevSil stages (frontend parse, elaboration, lint, backend compile, simulation runtime, UVM bridge) with Verilator-grade severity discipline: every failure class is reported with a stable code, standard clause reference, file:line:col, and actionable fix text — never silently swallowed, never duplicated per-stage.

- **Requirements (IDs):** INF-001 (diagnostics quality), QA-002 (no fake evidence), VER-007 (coverage/assert reporting), HDL-004 (IEEE compliance diagnostics)

- **Scope:**
  - Extend `ir::Diagnostic::Severity` { Info, Warning, Error } with `Fatal`
  - Stable diagnostic codes: `DSV-<nnnn>` (SystemVerilog), `DUVM-<nnnn>` (UVM bridge), `DSIM-<nnnn>` (runtime), `DLNT-<nnnn>` (linter reuse), `DBCK-<nnnn>` (backend)
  - One diagnostics funnel: every stage appends to `ir::CompileUnit::diagnostics`; no stage prints to stderr directly (except the final reporter)
  - Severity promotion policy: configurable `warning → error` (Verilator `-Werror-<code>` style) via CLI and lint config
  - `--Wno-<code>` / `-Wall` / `-Wpedantic` style suppression flags
  - Fatal = immediately aborts pipeline with non-zero exit; never continues to later stages
  - UVM severity mapping: `uvm_fatal` → Fatal, `uvm_error` → Error, `uvm_warning` → Warning, `uvm_info` → Info, with `uvm_report_*` verbosity thresholds

- **Out of scope:**
  - Diagnostics persistence in SQLite (post-MVP)
  - Cross-file fix-it auto-propagation beyond T-013 correction engine
  - IDE/LSP server protocol (post-MVP)

- **Architecture constraints:**
  - IR contract in `src/core/ir.h` preserved — Diagnostic changes are additive (new enum value + fields with defaults)
  - No GPLv2 code; severity **semantics** may follow Verilator's model but no Verilator source/header linkage
  - RAII, C++20, 4-space indent, Allman braces, 100 cols
  - Slang diagnostics are mapped, not re-parsed: slang_adapter translates Slang diagnostics → DevSil codes (Slang keeps AST authority)

- **Assigned workers:** hdl-compiler-engineer (frontend mapping), elaboration-engineer (IR fields), sim-engineer (runtime severities), qa-regression-engineer (tests)

- **Task breakdown:**
  1. IR: add `Fatal` to `Diagnostic::Severity`; add `std::string fix_hint;` and `uint32_t ieee_clause;` fields (additive)
  2. `src/core/diagnostics.h`: new `DiagnosticSink` (RAII) — single funnel API: `emit(severity, code, loc, message, fix_hint)`
  3. slang_adapter.cc: map Slang severity/AST diagnostics → DSV codes; keep Slang code in `message` for traceability
  4. native_engine.cc / verilator_engine.cc: replace direct `std::cerr` diagnostics with sink emissions (DSIM codes)
  5. main.cpp reporter: single exit-point printer honoring `--Werror`, `--Wno`, suppression config; exit codes: 0 pass, 1 error, 2 fatal
  6. CLI: `--Werror-<code>`, `--Wno-<code>`, `--diag-format gcc|json|msvc`
  7. Tests: one case per severity class + suppression + promotion

- **File ownership:** `src/core/ir.h` (additive), `src/core/diagnostics.h/.cc` (new), `src/frontend/slang_adapter.cc`, `src/runtime/native_engine.cc`, `src/runtime/verilator_engine.cc`, `src/main.cpp`, `tests/unit/diagnostics_test.cpp` (new)

- **Dependencies:** None (foundational; unblocks T-012 linter and T-017 multi-language)

- **Implementation plan:**
  - Phase A (IR + sink): enum extension + `DiagnosticSink`; zero behavior change
  - Phase B (frontend mapping): Slang → DSV table; golden-file test on all specimens
  - Phase C (runtime): engine error paths emit DSIM codes; `InfiniteLoop`/`Timeout` become Fatal with fix hints
  - Phase D (CLI/reporter): flags + final printer; `--diag-format json` for pipeline chaining
  - Phase E (UVM mapping in T-011): `uvm_fatal` → Fatal etc., documented in T-011, verified here

- **Test plan:**
  - `tests/unit/diagnostics_test.cpp`: severity ordering, suppression, promotion, JSON format, exit codes
  - Golden diagnostics files for `tests/specimens/*.sv` (each known issue pinned to its DSV code)
  - Negative tests: forced Slang error → Error (exit 1); engine `MAX_DELTA_CYCLES` exceed → Fatal (exit 2); `--Werror-SV2002` promotes unused-signal warning → Error (exit 1)
  - ctest integration: `Diagnostics_TESTS` target

- **Validation evidence:**
  - `src/core/diagnostics.h/.cc`: `DiagnosticSink` RAII funnel, `report_diagnostics()` with deterministic severity ordering (`Fatal` > `Error` > `Warning` > `Info`), `--Werror-<code>` promotion, `--Wno-<code>` suppression, and `gcc|json|msvc` formatters.
  - `src/frontend/slang_adapter.cc`: maps Slang diagnostics to `DSV-FRONT-*` codes through `DiagnosticSink`.
  - `src/runtime/native_engine.cc` & `src/runtime/verilator_engine.cc`: emit `DSIM-9001`..`DSIM-9106` through `SimResult::diagnostics`.
  - `src/main.cpp`: `--Werror-<code>`, `--Wno-<code>`, `--diag-format gcc|json|msvc` wired; exit codes `0` (pass), `1` (error), `2` (fatal).
  - `ctest -R '^Diagnostics_TESTS$'` **10/10 PASSED** (`0.14s`); full `ctest` **22/22 PASSED**.

- **Independent review:** code-reviewer agent after Phase B and Phase D

- **Integration:** `make test` / ctest; `logs/execution_trace.log` append per repo rule

- **Known limitations:** Slang diagnostic codes are prefixed, not replaced (user can cross-reference Slang docs); UVM runtime severity dynamic demotion (e.g., `uvm_info` at high verbosity) deferred to T-011

- **Deliverables:** `src/core/diagnostics.h/.cc`, IR additive fields, CLI flags, test suite, golden files, updated `SKILL_ROUTING_MATRIX.md` row

- **Founder approval gate:** GATE 3 (Core model/interfaces) — evidence: this mission doc + ADR for diagnostics funnel

## Severity semantics (normative for all stages)

| Severity | Meaning | Exit code | Pipeline continues? | Verilator analog |
|----------|---------|-----------|---------------------|------------------|
| Info | Elaboration note, optimization remark | 0 | Yes | `%Info` |
| Warning | Suspicious but IEEE-legal; likely design bug | 0 | Yes | `%Warning` |
| Error | IEEE violation or unsimulatable construct | 1 | No (stop before sim) | `%Error` |
| Fatal | Internal invariant broken / unrecoverable config | 2 | No (abort now) | `%Fatal` |

Rules (all stages):
1. **No silent misbehavior.** Unsupported construct ⇒ Error with DSV code + IEEE clause number.
2. **No duplicate reports.** A diagnostic raised at parse is not re-raised at lint; lint only adds *new* findings.
3. **Every Fatal is a bug or a hard resource limit** (delta-cycle overflow, OOM guard) — never a user-input error (those are Errors).
4. **Warnings are deterministic** across runs (no timing-dependent warnings in multi-seed regressions; seed-dependent findings are Info).

## Initial DSV code table (seed set, extended by T-012 lint rules)

| Code | Severity | IEEE 1800-2017 clause | Condition |
|------|----------|----------------------|-----------|
| DSV-0101 | Fatal | — | Slang internal abort (parse crash) |
| DSV-1001 | Error | §6.8 | Unmatched `begin`/`end` |
| DSV-1002 | Error | §6.18 | Missing `endmodule`/`endinterface` |
| DSV-2001 | Warning | §6.4 | Implicit 4-state → 2-state truncation under 2-state mode |
| DSV-3001 | Warning | §6.5 | Signal declared but never driven and never read |
| DSV-4001 | Warning | — | Non-synthesizable construct in `always_comb` (`$random`) |
| DSV-5001 | Error | §14 | Assertion property not supported by engine (with clause cite) |
| DSV-6001 | Warning | §13.3 | Modport direction mismatch |
| DSV-6002 | Error | §13.9 | Clocking block skew unsupported (partial support notice) |
| DSV-7001 | Warning | §7.4 | Virtual interface used without full resolution support |
| DSIM-9001 | Fatal | §6.6 | Delta-cycle overflow (`MAX_DELTA_CYCLES`) — probable combinational loop |
| DSIM-9002 | Fatal | — | Out-of-memory guard tripped (`--max-memory`) |
| DSIM-9003 | Error | — | Timeout reached (`--duration` exceeded by design activity) |
| DUVM-5001 | Fatal | IEEE 1800.2 | `uvm_fatal` executed at runtime |
| DUVM-5002 | Error | IEEE 1800.2 | `uvm_error` executed at runtime |
| DUVM-5003 | Warning | IEEE 1800.2 | `uvm_warning` executed at runtime |
| DBCK-8001 | Error | — | Backend emission failure (LLVM text/machine) |
