# DevSil Professional Reporting Guidelines & Architecture Analysis

This document records the analysis of DevSil's reporting infrastructure, the gap
analysis against commercial EDA coverage browsers (Questa, Xcelium, VCS,
Riviera-PRO), and authoritative technical guidelines for interpreting reports.

## 1. Existing Reporting Architecture

| Component | Path | Responsibility |
|---|---|---|
| Coverage collector | `src/runtime/coverage.{h,cc}` | Records line hits, branch true/false hits, assertion pass/fail, and bit toggles in memory (LRU-capped), then persists them to SQLite (`coverage_file`, `line_hits`, `bit_toggles`, `assertion_hits`, `branch_hits`). |
| Coverage report reader & HTML exporter | `src/cli/coverage_report.{h,cc}` | Reads the SQLite DB, loads source files for inline annotation, formats text summaries, and emits a self-contained offline HTML report. |
| Frontend source locations | `src/frontend/slang_adapter.cc` | Populates `ProceduralBlock::loc` (`file`, `line`, `col`) from Slang's `SourceManager` so IR coverage IDs map to real source lines. |
| Lint engine | `src/lint/sv_linter.{h,cc}` | Runs IEEE 1800 rules with severity/risk levels, JSON output (`to_json()`), dry-run diff previews, backup, and undo. |
| Simulation JSON summary | `src/main.cpp` (`--sim-json`) | Emits run status, engine, events, delta cycles, waveform path, diagnostics counts, and measured runtime telemetry (`wall_time_ms`, `cpu_time_ms`, `peak_rss_kb`). |
| Multi-seed coverage merge | `src/runtime/scale_coverage_gui.h` (`--merge-coverage`) | Merges line/toggle hit maps into JSON/HTML summaries. |

## 2. Gap Analysis (Before vs. Enhanced Browser)

| Area | Previous State | Enhancement Applied |
|---|---|---|
| Layout & Navigation | Flat stacked `<section>` cards | Split-pane commercial EDA coverage browser: `Design` tree + `Hierarchy / Units` tree + bottom quick-switch metric strip + multi-tab main detail pane. |
| Cumulative Rollup | Individual cards only | Header cumulative rollup strip (`LC`, `BC`, `TC`, `AC`, `FC`) using `n/d` for uncollected metrics (never fabricated `0%`). |
| Visual Feedback | Text badges only | Inline SVG coverage bars generated directly from measured SQLite counts; color-coded hierarchical tree-table cells (`Covered`, `Partial`, `Uncovered`, `Not instrumented`, `n/d`). |
| Interactivity | Search + status dropdown on source lines | Multi-tab workspace, scope selection from the left tree, search, status filter, sortable tables, expand/collapse controls, and print/PDF stylesheet. |
| Truthfulness & Standards | Single notice paragraph | Dedicated `Guidelines & Standards` tab distinguishing standards, tool behavior, and engineering best practices. |
| Known Unsupported Metrics | Functional (`covergroup`/`coverpoint`/`cross`), expression, condition, FSM, path | Explicitly labeled `Not collected` / `n/d` — no fabricated scores or bins. |

## 3. Authoritative Technical References

1. **IEEE Std 1800-2023 (SystemVerilog)** — Language semantics for `covergroup`, `coverpoint`, `cross`, bins, goals, assertions (`assert`/`cover property`), and event scheduling regions.
2. **IEEE Std 1800.2-2020 (UVM)** — Verification methodology, component hierarchy, phase execution, and report server conventions.
3. **Accellera UCIS 1.0 (Unified Coverage Interoperability Standard)** — Standard coverage data model distinguishing measured zero from absent/uncollected data (planned in `MISSION_T-050.md` / `T-053`).
4. **Commercial EDA Tool Conventions (Siemens Questa, Cadence Xcelium, Synopsys VCS, Verilator)** —
   - Hierarchical `Design` / `Hierarchy` / `Units` tree navigation with cumulative rollup (`SC`/`LC`, `BC`, `TC`, `AC`, `FC`).
   - Tabbed metric views with `Hits`, `Goal / At Least`, and `Status` columns.
   - Explicit `n/d` (no data / not collected) notation so unimplemented metrics are never confused with `0%`.

## 4. Engineering Guidelines (Standards vs. Tool Behavior vs. Best Practices)

- **Formal standard:** Code coverage (line/statement/branch/toggle) measures which RTL constructs executed during simulation; functional coverage (`covergroup`/`coverpoint`/`cross`) measures which verification-plan scenarios were exercised. They are complementary and must never be conflated.
- **Tool-specific behavior (DevSil current):**
  - Procedural statements currently attribute hits to their enclosing procedural-block location (`pb.loc`).
  - Toggle coverage currently stores hashed signal IDs and bit indices rather than hierarchical signal names.
  - Functional coverage (`covergroup`/`coverpoint`/`cross`), expression, condition, FSM, and path metrics are currently **not collected** (`n/d`).
- **Recommended engineering practice:**
  - **100% coverage does not prove verification completeness.** Closure requires reviewed assertions, functional-coverage sign-off against the verification plan, justified waivers for unreachable code, and clean lint/regression results.
  - Treat `n/d` as a **measurement gap** (missing instrumentation or disabled option), never as `0%` failure or `100%` pass.
  - Review lint diagnostics by severity (`Error` → `Warning` → `Info`), track waivers explicitly, and prefer fixing root causes over blanket suppressions.
