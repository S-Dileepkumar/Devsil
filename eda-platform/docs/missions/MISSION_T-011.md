# Mission T-011 — All-in-One Coverage: Built-in Coverage Database During Simulation

Purpose: mission record per MISSION_TEMPLATE.md for T-011 (§15 of the EDA project document).

- **Objective:** Implement built-in coverage collection during simulation with lightweight inline counters and a single database file output at simulation completion.

- **Requirements (IDs):** VER-007 (coverage stub records), INF-005 (LRU cache eviction)

- **Scope:**
  - Line coverage counters embedded in compiled code
  - Bit-toggle coverage measurement
  - Assertion coverage tracking
  - SQLite database output format
  - Coverage report generation CLI

- **Out of scope:**
  - Functional coverage (deferred to post-MVP)
  - Cross-module coverage aggregation
  - External coverage formats (UCIS, etc.)

- **Architecture constraints:**
  - No raw new/delete
  - Additive changes to IR and runtime
  - C++20, RAII, 4-space indent, Allman braces, 100 cols

- **Assigned workers:** sim-engineer (coverage counters), elaboration-engineer (IR), qa-regression-engineer (tests)

- **Task breakdown:**
  1. Implement coverage counter injection in IR generation
  2. SQLite database schema for coverage data
  3. Coverage query/report CLI command
  4. LRU eviction for coverage cache (INF-005)

- **File ownership:** `src/runtime/`, `src/core/ir.h` (additive), `src/cli/`, `tests/unit/`

- **Dependencies:** T-008 (cache integration), T-007 (simulation engine)

- **Implementation plan:**
  - **Phase 1:** Coverage counter design - inline instrumentation
  - **Phase 2:** SQLite database schema (coverage_file table, line_hits, bit_toggles)
  - **Phase 3:** Report generation in CLI
  - **Phase 4:** LRU cache eviction policy

- **Test plan:**
  - `ctest` green: `coverage_test`, `coverage_db_test`
  - Coverage accuracy: compare instrumented vs expected hits
  - Database query tests: coverage_file, line_hits tables

- **Validation evidence:** 2026-12-13 — all phases complete
  - Phase 1 (IR): `Stmt::coverage_id` + `assign_coverage_ids()` + `coverage_locations_for()` — tests `CoverageIR_TESTS` 4/4 PASS (ctest 0.04s)
  - Phase 2 (DB + engine): `CoverageDatabase` with hit/toggle/assertion counters, batched SQLite write, LRU eviction (INF-005). Vendored `sqlite3` 3.45.1 static lib (`third_party/sqlite/`). Engine instrumentation in `NativeSimEngine`: `execute_stmt` (line hits), `apply_signal_value`/`apply_nba_updates` (bit toggles via `record_toggles`), end-of-run `write_db()`. Tests `CoverageEngine_TESTS` 4/4 PASS (ctest 0.04s)
  - Phase 3 (CLI): `--coverage`, `--coverage-output`, `--clock` flags in `src/main.cpp`; `CoverageReport` reader/format in `src/cli/coverage_report.{h,cc}`. Auto-prints report at end of `--sim native --coverage`.
  - Phase 4 (integration): End-to-end test `CoverageIntegration_TESTS` 2/2 PASS — hand-built IR (initial + always_ff) runs with coverage, DB written, report prints non-zero line/toggle counts.
  - **Full ctest**: 18/18 PASS (99.19s) incl. all prior suites + 3 new coverage suites.
  - **CLI demo**: `./build/src/DevSil tests/specimens/ff_counter.sv --sim native --duration 200 --clock clk --coverage --coverage-output /tmp/t011_e2e.db` → writes 40 KB SQLite DB, prints:
    ```
    --- Line Coverage ---
      2/2 lines covered (100.0%)
    --- Assertion Coverage ---
      (no assertions recorded)
    --- Bit Toggle Coverage ---
      2 (signal,bit) sites, 2 total toggles
    ```

- **Independent review:** code-reviewer agent PASS-WITH-FINDINGS (2026-12-13, full T-011 diff). Findings #1 (silent SQLite write failure) and #2 (bit-toggle key packing collides for bit_index >= 64) — both FIXED: `write_db()` now logs `sqlite3_errstr`/`errmsg` on open/schema failure and `NativeSimEngine::run()` propagates write failure as `SimResult::Status::Error`; `record_toggle` rejects out-of-range bit_index with a once-per-run warning. Finding #3 (LRU entry-byte estimate) — FIXED by fudge factor (72/40/112 bytes) with documented estimate. Nits: `--coverage-output` without `--coverage` now warns (CLI nit fixed); schema-version/stale-DB nit accepted as-is (MVP). Post-fix regression: full ctest **18/18 PASSED**.

- **Integration:** coverage report accuracy validated against known stimulus (posedge counter toggles match DB rows)

- **Known limitations:** Coverage stub only; no functional coverage yet. CLI `--clock` added to make coverage demonstrable (pre-existing engine gap). Aggregation per (file,line) may merge multiple statements.

- **Deliverables:** Coverage database (SQLite); `--coverage` CLI; LRU eviction (default 64 MiB cap, INF-005).

- **Founder approval gate:** GATE 2 — **APPROVED**

## Scope decision log

- Defervhdl language support to T-012 milestone
- Defer functional coverage to post-MVP
- Source: _possible_features_list_ category "Tracking & Checking Bugs" → "All-in-One Coverage"