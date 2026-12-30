# Mission T-046 — Native Coverage HTML Reports

- **Objective:** Export a navigable, offline HTML report for coverage measurements actually
  recorded by the DevSil native runtime.
- **Requirements (IDs):** VER-007, QA-coverage-reporting.
- **Scope:** HTML export for source-location hits, optional branch arms, assertion outcomes,
  and signal-bit toggles; safe source escaping; explicit unavailable-metric labels; CLI output.
- **Out of scope:** Adding instrumentation for condition/function/path/FSM/expression coverage
  or SystemVerilog covergroups, coverpoints, crosses, and bins.
- **Architecture constraints:** Reuse the approved T-011 SQLite database and native runtime;
  do not infer coverage for uninstrumented locations or link GPLv2 Verilator.
- **Capability mapping:** Existing C++ subsystem route → C++ syntax checks and focused GTests;
  project code-review route → session `code-review` agent; no matching coverage skill, plugin,
  or workflow was available. Parallel validation and file-level secret scanning tools were
  unavailable.
- **Assigned workers:** Main implementation; independent session code-review agent.
- **Task breakdown:** Read database; render interactive single-file HTML; wire CLI output;
  test database, branch persistence, source escaping, invalid schema, and repeated DB runs.
- **File ownership:** `src/cli/coverage_report.{h,cc}`, `src/main.cpp`, `src/runtime/`,
  `src/core/ir.h`, focused coverage tests, README/guide, and management records.
- **Dependencies:** Existing T-011 SQLite schema and native simulation engine.
- **Implementation plan:** Keep unsupported metrics explicitly unavailable. Default HTML path is
  the coverage database path with `.html`; allow `--coverage-html <path>`.
- **Test plan:** Compile changed C++ directly and run focused coverage engine/integration GTests.
- **Validation evidence:** Directly built and ran `CoverageEngineTest` (5/5 passed) and
  `CoverageIntegrationTest` (3/3 passed). Changed C++ and test sources passed syntax checks.
  CMake/CTest was not run because CMake is unavailable.
- **Independent review:** Session `code-review` identified four findings (stale database
  accumulation, output-path collision, unchecked SQL failures, and invalid-schema handling);
  changes were applied and focused tests passed afterward.
- **Integration:** CLI writes a default offline HTML report or the path selected with
  `--coverage-html`; database and source overwrite collisions are rejected.
- **Known limitations:** Functional coverage and condition/function/path/FSM/expression metrics
  have no instrumentation/data model and remain unavailable. IR currently attributes
  procedural statements to their enclosing block location, not exact statement lines.
- **Deliverables:** Single-file HTML report with summary, source-line drilldown, branch arms,
  assertions, toggle counts, search/status filters, print support, timestamp, tool version,
  escaped source text, and offline styling/script.
- **Founder approval gate:** The report reuses the existing T-011 data model; full functional
  coverage expansion requires a separately approved architecture and frontend/runtime
  instrumentation mission. That broader requirement remains blocked.
