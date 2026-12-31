# DevSil — `v0.3.0` Plan: Engineering Every Layer to **10 / 10**

> **Guiding Principle:** *Zero placeholder flags.* Every CLI option and engine subsystem listed here must visibly change runtime behavior and ship with a failing-if-broken CTest suite.

**Baseline (`v0.2.0`):** `29/29` CTest (real Slang+LLVM+Verilator) · `25/25` CTest (stub) · `sv-tests` `98.6%` (`635/644`) · Accellera `uvm-core` elaborates with `0 errors` · `66/84` `common_cells` · `mem-tb`, `uvm_tb_cross_bar`, `verilator-uvm-example` pass elaboration.

---

## 1. Scoreboard: Current (`v0.2.0`) → Target (`v0.3.0+`)

| Layer | `v0.2.0` | Target | Key Engineering Deliverable |
| :--- | :---: | :---: | :--- |
| **SystemVerilog Frontend & Elaboration** | `9.0` | **`10.0`** | Serialized `uvm-core` AST cache (`<0.5s` warm), FuseSoC `.core` ingestion, `sv-tests` `100%` |
| **Architecture & Legal Cleanliness** | `9.0` | **`10.0`** | Maintain strict Apache-2.0 core / external-process GPLv2 boundary; zero warnings under `-Werror` |
| **CI/CD & Repo Hygiene** | `8.5` | **`10.0`** | Trend dashboard from nightly `compliance.yml`, sanitizer (ASan/UBSan) CI job, multi-OS matrix |
| **Developer UX, Logs & Waveforms** | `7.5` | **`10.0`** | Direct binary `.fst` reader in `waveform_viewer.html`, click-to-source cross-probing from `X`/assert failures |
| **RTL Simulation Engine (Native & Compiled)** | `5.5` | **`10.0`** | Full IEEE 1800-2017 §6.6 `#0` scheduling, multi-clock CDC, LLVM `--4state` + cross-module compiled kernel benchmarked vs. Verilator |
| **Runtime UVM / OOP / Constrained Random** | `3.5` | **`10.0`** | **North Star:** Execute `antmicro/verilator-uvm-example` → `mem-tb` → `uvm_tb_cross_bar` → OpenTitan IP DV end-to-end to `UVM TEST PASS` |
| **Performance, Multicore & Scale** | `4.0` | **`10.0`** | Real worker-thread pool driven by `StaticPartitioner`, optional `jemalloc`, 100K-gate multi-clock benchmark |
| **Verilator 5.x Feature Parity** | `4.0` | **`10.0`** | Every CLI flag wired into runtime instrumentation + verified by dedicated CTest (zero stubs) |

---

## 2. Phased Execution Plan (`v0.3.0` — Runtime Depth First)

### Phase 1 — Kill Flag Debt & Harden Runtime Assertions (**T-045**, *in progress*)
- ✅ Wire `--no-assert` (`SimConfig::enable_assert`) into `NativeSimEngine` `Observed`-region SVA evaluation.
- ✅ Wire `--no-stop-fail` (`SimConfig::no_stop_fail`) to downgrade `DSV-5001` from `Error`/`Fail` to `Warning` and continue simulation.
- ✅ Wire `--coverage-branch` (`SimConfig::coverage_branch`) to track real `If` branch arm hits in `NativeSimEngine`.
- Next: expose `branch_coverage_pct` in `--sim-json` & coverage report, and add failing-if-broken tests to `DpiSvaRuntime_TESTS`.

### Phase 2 — First End-to-End Real UVM Simulation (**T-046** — North Star)
Target: **`antmicro/verilator-uvm-example`** running natively through `NativeSimEngine` to `UVM TEST PASS` with valid `.fst` waveform and `--sim-json` report.
1. Lower Slang `ClassType` definitions, properties, inheritance, and method bodies from `slang_adapter.cc` into `SvClassRegistry`.
2. Wire `virtual interface` handles to live `NativeSimEngine` signal storage (bidirectional reads/writes with delta-cycle wakeups).
3. Connect `run_test()` → `UvmPhaseRunner` (`build` → `connect` → `run` → `report`).
4. Lower `randomize()` + `with {}` constraints into `SvConstraintSolver` with seed determinism (`--seed N`).
5. Validate `mem-tb` and `uvm_tb_cross_bar` next using the exact same runtime path.

### Phase 3 — True Multicore, LLVM `--4state` & Performance Benchmarks (**T-047**)
1. Wire `StaticPartitioner` (`--threads N`) to a C++20 worker-thread pool with deterministic delta-cycle barriers inside `NativeSimEngine`.
2. Extend `llvm_machine_emitter.cc` with 4-state `x_mask`/`z_mask` lowering, cross-module instance calls, and loop unroll control (`--unroll-limit`).
3. Add optional `jemalloc` allocator support in `CMakeLists.txt` (Linux Release).
4. Add repeatable benchmark script comparing `--sim native` vs. `--sim compiled` vs. `--sim verilator` on a 10K–100K-gate workload.

### Phase 4 — Serialized UVM Cache & Universal Frontend (**T-048**)
1. Serialize parsed Accellera `uvm-core` AST state into `.devsil_cache/` (target: `<0.5s` warm `--with-uvm`).
2. Add lightweight FuseSoC `.core` parser/emitter so `lowRISC/opentitan` and `Cores-VeeR-EL2` elaborate in one command.
3. Upgrade `sv_linter.cc` from line-based rules to Slang AST rules (CDC, inferred latch, width truncation, unused signals).
4. Close remaining `6` `sv-tests` timescale-mismatch errors and `sequences` (`0/6`) concurrent SVA event expressions.

### Phase 5 — Verilator 5.x Runtime Parity & Pro Debug GUI (**T-049**)
Every remaining CLI flag gets real runtime behavior + CTest:
- `--coverage-fsm` (state/arc instrumentation from Slang AST `always_ff` enums)
- `--coverage-expr` (boolean sub-expression toggles)
- `--coverage-max-bins <N>` (covergroup bin registry cap)
- `--no-sched-zero-delay` (`#0` delta-delay scheduler toggle)
- `--func-recursion-depth <N>` (interpreter call-stack guard)
- `--trace-saif` (toggle-count SAIF writer alongside VCD/FST)
- `src/gui/waveform_viewer.html`: direct binary `.fst` decoding + click-to-source cross-probing from `X`/assert failures.

### Phase 6 — CLI Observability & Coverage Interoperability (**T-050–T-055**, *PLANNING*)
This phase is planned only and requires GATE 2 approval before implementation. It adapts
useful public patterns from Xezim without copying implementation code or changing DevSil's
license boundaries.
1. **T-051:** Add opt-in, schema-versioned, one-line JSON run statistics (wall time, CPU time,
   peak RSS, and simulation time when available); preserve all default output.
2. **T-052:** Enforce the reporting contract that a measured zero differs from unavailable or
   uncollected data; never claim unsupported covergroup or expression metrics.
3. **T-053:** Export measured, source-backed SQLite coverage to UCIS 1.0 XML. Depend on T-052;
   omit unsupported/untraceable records rather than manufacturing IDs, bins, or hits.
4. **T-054:** Add `--parse`, `--compile`, and `--simulate` with tested stage boundaries while
   retaining positional report-only behavior and existing `--sim` usage.
5. **T-055:** Add opt-in `--tee <file>` transcript capture without changing console output or
   exit behavior; surface file-write failures.
6. Gate completion on focused CTest coverage for compatibility, serialization, truthful
   coverage availability, mode selection, and transcript errors.

---

## 3. Quality Gate for Every Task
A task is only marked `COMPLETED` on `TASK_BOARD.md` when:
1. Code compiles cleanly under C++20 `-Wall -Wextra -Wpedantic -Werror` on **both** real (Slang+LLVM) and stub builds.
2. A dedicated CTest fails if the feature is broken.
3. Measured results (never estimates) are logged in `CHANGELOG.md` and `TASK_BOARD.md`.
4. Changes are pushed through `scripts/git_sync.sh` with clean working tree.
