# DevSil — Commercial-Grade EDA Roadmap (`v0.2.0` → `v1.0.0`)

**Current Baseline (`v0.2.0`, 2026-12-29):** `T-001`–`T-043` + `T-P0` + `T-FST` + `AI-016`–`AI-025` `COMPLETED`
- **CTest:** **`29 / 29` (100% PASSED, `120.74s`)** on real Slang `v12.2.0` + LLVM 18 + Verilator 5.020
- **`chipsalliance/sv-tests`:** **`635 / 644` (`98.6%`)** expected-pass with `--with-uvm` · **`68 / 72` (`94.4%`)** expected-fail rejected
- **Accellera `uvm-core` (IEEE 1800.2-2020):** Full `uvm_pkg.sv` elaborates with `0 errors`; 13-file `mem-tb`, `yuravg/uvm_tb_cross_bar`, and `antmicro/verilator-uvm-example` all pass (`0 errors`, `92.6%` cleaner diagnostics on `mem-tb`: `1,197` → `89`)
- **Open-Source Silicon RTL:** OpenTitan `timer_core.sv` (elab+sim+VCD), `uart_core.sv` (elab, 8 modules), `opentitan.f` & `rv_timer.f` (0 errors, backend `cache-hit`), PULP `common_cells` **`66 / 84` (`78.6%`)** with `-y` + `+libext+.sv`
- **CI/CD:** `ci.yml` (stub, LLVM 18 + release package, cached real Slang `v12.2.0`), `release.yml` (gated tag releases), `compliance.yml` (nightly open-source scorecard)

> **Legal & IP Guardrail:** Per `eda-platform/docs/features_without_legal_issuses`, all implementations follow public IEEE standards (1800, 1364, 1800.2, UCIS) and Apache-2.0 components only — zero proprietary formats (WLF/UCDB) or GPLv2 linkage (Verilator stays strictly external-process).

---

## 1. Completed Milestones (`v0.1.0` → `v0.2.0`)

### Phase A — Compiled Simulation & Full SV Runtime (`T-024`–`T-026`) ✅
- **T-024:** `CompiledKernel` + `CompiledSimEngine` (`--sim compiled`, `.o` → `.so` → `dlopen`).
- **T-025:** 4-state `X`/`Z` propagation (`--4state`), `case`/`casez`/`casex`, `always_latch`, `for`/`while`.
- **T-026:** Live `Active`-region DPI-C queue dispatch + `Observed`-region SVA (`assert`/`cover` → `DSV-5001`).

### Phase B — SV OOP, Constrained Random & UVM Foundations (`T-027`–`T-029`, `T-037`–`T-038`) ✅
- **T-027–T-029:** `SvClassRegistry`, `SvVirtualInterface`, dynamic arrays/queues/mailbox/semaphore, `SvConstraintSolver`, `UvmConfigDb`, `UvmPhaseRunner`.
- **T-037–T-038:** Expanded clean-room `third_party/uvm/` (`uvm_root::get()`, `uvm_report_server`, `uvm_severity`, `p_sequencer`, `$time`-stamped logs) and integrated official **Accellera `uvm-core` (IEEE 1800.2-2020)** in `--with-uvm` with auto `uvm_pkg.sv` deduplication.

### Phase C — Scale, Coverage Merge, GUI & Debugability (`T-030`–`T-032`, `T-035`–`T-036`, `T-039`–`T-040`) ✅
- **T-030–T-032:** `StaticPartitioner` (`--threads N`), FNV-1a param hash, `MergedCoverageDb` (JSON/HTML), HTML5 waveform viewer.
- **T-035:** Sequential `always_ff` edge detection & unary ops (`~`, `!`) in `llvm_machine_emitter.cc`, 15-rule `sv_linter.cc`, OpenTitan `rv_timer_lite` FST sim, `sv-tests` **`98.6%` (`635/644`)**.
- **T-036:** Rebuilt `src/gui/waveform_viewer.html` (AXI/TileLink-UL grouping, 4-state rendering, `.fst` `fst2vcd` guidance), synced `docs/*.html`, added cached real Slang `v12.2.0` CI job.
- **T-039–T-040:** Filtered vendored `uvm-core` advisory noise (`1,197` → `89` diagnostics), fixed `llvm_emitter.cc` hierarchical ports, added `extractSignals()` for module-internal `VariableSymbol`/`NetSymbol`, `.devsil_cache/uvm_core.stamp` + `--uvm-fast`, full **`29/29` CTest green**.

### Phase D — Universal CLI, Packaging, Compliance & AI Interfaces (`T-033`–`T-034`, `T-041`–`T-043`, `AI-016`–`AI-025`) ✅
- **T-033–T-034:** Release packaging CI check, `--threads` & `--merge-coverage` CLI, full compliance sweeps.
- **T-042–T-043:** `--single-unit`, `-y`/`-v`/`+libext+` forwarding to Slang, recursive `-f`/`-F` filelist parser (`${ENV_VAR}` expansion, cycle guard), `--sim-json` structured summary report, nightly `.github/workflows/compliance.yml` scorecard.
- **AI-016–AI-025:** External-process Ollama adapter + `AiPlatformRouter` / `SimOracleValidation` interfaces.

---

## 2. Next Phase — `v0.3.0`: Full Runtime Execution & Scale

| Task ID | Milestone | Scope & Exit Criteria |
|---|---|---|
| **T-044** | **Live SV OOP & UVM Execution in `NativeSimEngine`** | Lower Slang AST `ClassType`, `virtual interface`, `mailbox`/`semaphore`, dynamic arrays/queues, and `run_test()` phases directly into `NativeSimEngine` so `mem-tb`, `verilator-uvm-example`, and `uvm_tb_cross_bar` *simulate* end-to-end to `UVM TEST PASS`. |
| **T-045** | **Serialized UVM AST Cache** | Persist parsed Accellera `uvm-core` compilation state under `.devsil_cache/` so repeated `--with-uvm` runs drop from ~14s to `<0.5s` warm. |
| **T-046** | **Real Multicore Evaluation (`--threads N`)** | Wire `StaticPartitioner` partitions to parallel worker threads inside `NativeSimEngine` with deterministic delta-cycle barriers and Verilator parity check. |
| **T-047** | **LLVM `--4state` & Benchmark vs. Verilator** | Add 4-state `x_mask`/`z_mask` lowering and cross-module hierarchy to `llvm_machine_emitter.cc`; publish repeatable `--sim compiled` vs. `--sim verilator` speed benchmarks. |
| **T-048** | **Slang-AST Linter & Compliance Closure** | Upgrade `sv_linter.cc` checks to leverage Slang AST (CDC, inferred latch, width truncation, unused signals); close remaining `6` `sv-tests` timescale-mismatch failures and `sequences` (`0/6`) concurrent SVA expressions. |

### Phase E — CLI Observability & Coverage Interoperability (T-050–T-055; PLANNING)

This phase is planned work informed by Xezim's public CLI/reporting patterns; it is not
implemented or approved for execution. Keep the work clean-room and preserve DevSil's
Apache-2.0 licensing and existing GPLv2 process boundary.

| Task ID | Milestone | Scope & Exit Criteria |
|---|---|---|
| **T-050** | **Mission plan / integration umbrella** | Coordinate child tasks T-051–T-055 under `MISSION_T-050.md`; GATE 2 approval is required before implementation. |
| **T-051** | **Opt-in machine-readable run statistics** | Add an opt-in JSON footer with schema version, wall time, CPU time, peak RSS, and simulation time when available. Emit one JSON object on one line without changing default output; omit measurements unavailable on the host. |
| **T-052** | **Truthful coverage availability** | Preserve the distinction between measured zero and uncollected/unavailable. No unsupported covergroup, coverpoint, cross, bin, expression, condition, function, path, or FSM result may be represented as a measured zero. |
| **T-053** | **UCIS 1.0 XML coverage export** | Export eligible, source-backed data from the existing SQLite database. Validate XML escaping and input/error handling; do not invent source IDs, bins, or samples. Depends on the T-052 availability contract. |
| **T-054** | **Explicit CLI execution modes** | Add `--parse`, `--compile`, and `--simulate` with tested stage boundaries. A positional invocation without a mode remains report-only; existing `--sim` behavior remains compatible. |
| **T-055** | **Opt-in transcript capture** | Add `--tee <file>` while retaining normal console routing and exit behavior; report file-write failures. Coordinate shared CLI output plumbing with T-054. |

**Exit gate:** focused CTest coverage must verify output compatibility, JSON shape and
availability, UCIS data fidelity, unsupported-metric handling, mode selection, and transcript
failure behavior before any child task is marked complete.

---

## 3. Long-Term — `v1.0.0` Commercial Readiness
- **Full OpenTitan & VeeR-EL2 SoC Simulation:** FuseSoC `.core` generator/adapter + full peripheral testbench execution with `.fst` waveforms.
- **Interactive Debug GUI Pro:** Direct binary `.fst` decoding (WASM/native helper), source-line cross-probing from red `X`/failed assertions, and UVM topology viewer.
- **Cross-Platform Packaging:** Automated Linux, WSL2, and macOS release artifacts plus Cocotb VPI/VHPI adapter.
- **Post-Parity AI Copilot:** Simulation-validated RTL/TB generation and RAG over `--sim-json` + failing waveforms/diagnostics.
