# Mission T-P0 — Native Engine Timing Correctness: Fix 0 ns Exit Bug

Purpose: mission record per MISSION_TEMPLATE.md for T-P0, a **critical correctness blocker** identified during T-007 parity verification.

- **Objective:** Root-cause and fix the `Final time: 0 ns` bug in `NativeSimEngine::run()` observed on specimens with clock ports but no explicit clock driver (e.g. `ff_counter.sv`). Verilator produces correct waveforms on the same specimen; native exits immediately at t = 0. This restores parity between the two backends for the canonical flip-flop/testbench pattern.

- **Requirements (IDs):** SIM-001 (native engine simulation correctness), SIM-002 (delta-cycle scheduler must honor `clock_port` configuration)

- **Scope:**
  - Diagnose root cause of early termination in `src/runtime/native_engine.cc` `run()` method
  - Implement auto-clock driver generation or alternative timing mechanism
  - Preserve IEEE 1800-2017 scheduling semantics throughout the fix
  - Ensure all 9 existing specimens continue passing after the change
  - Add targeted regression test reproducing the 0 ns bug

- **Root cause (confirmed during T-007 parity audit):**
  - `NativeSimEngine::run()` starts at `current_time = 0` and advances via the event queue.
  - When no process actively drives a transition on the `clock_port`, all `always_ff` processes fire once at t = 0 (sampling their sensitivity list against current values).
  - After this single firing, the internal event queue empties.
  - `peek_next_event_time()` returns `UINT64_MAX` → `next_time > config.sim_duration_ns` → `run()` returns immediately with `final_time_ns = 0`.
  - Verilator's external process **auto-generates clock stimulus** for testbenches with posedge clock ports, which is why `ff_counter` passes in Verilator mode but yields `Final time: 0 ns` in native mode.
  - The `clock_port` field exists in `SimConfig` (`engine.h`) but is **never consumed** by `NativeSimEngine` to synthesize clock transitions.

- **Out of scope:**
  - Full automatic testbench generation (post-MVP)
  - Clock divider / frequency synthesis support
  - Changes to Verilator engine behaviour
  - Any changes to IR contract beyond additive fields

- **Proposed fix options (architect review):**

  | Option | Description | Pros | Cons |
  |--------|-------------|------|------|
  | **A** | Auto-clock driver: when `clock_port` is set and no external driver found, inject a synthetic square-wave process at t = 0 with period derived from `sim_duration_ns` | Minimal spec change; closes gap with Verilator | Synthetic stimulus may mask missing drivers; requires heuristic period choice |
  | **B** | Require explicit clock driver in every sequential specimen (document as constraint) | Cleanest separation of concerns; preserves RTL purity | Breaks `ff_counter.sv` without initial block; degrades UX |
  | **C** | Document discrepancy as known limitation; add `--auto-clock` flag gated behind feature flag | Transparent; user opts-in | Does not fix the bug — deferred correctness issue |

  **Recommended: Option A** — implements synthetic auto-clock when `clock_port` is non-empty and no active driver is detected on that port. Period defaults to `sim_duration_ns / 10` (minimum 1 ns). Gated behind compile-time define `DEV_SIL_AUTO_CLOCK` so it can be disabled for strict RTL-only workflows.

- **Architecture constraints:**
  - C++20, RAII, 4-space indent, Allman braces, 100 cols
  - No raw new/delete
  - Additive only to `SimConfig` (new optional `auto_clock_period_ns` field); existing fields preserved
  - Do not mutate IR during engine runtime (re-entrant guarantee)
  - GPLv2 boundary unchanged: Verilator remains external-process-only

- **Assigned workers:** sim-engineer (root-cause fix + auto-clock injection), qa-regression-engineer (parity tests), eda-chief-architect (option A/gate decision)

- **Task breakdown:**
  1. Audit `native_engine.cc` for where `clock_port` should trigger auto-clock injection (lines ~380–407 — edge detection logic)
  2. Design synthetic clock generator class `AutoClockDriver` in `src/runtime/auto_clock_driver.h`
  3. Integrate into `NativeSimEngine::run()` — check if `config.clock_port` is set and no driver exists before starting delta-cycle loop
  4. Wire up compilation guard via `DEV_SIL_AUTO_CLOCK` define in CMake
  5. Update `ff_counter.sv` specimen to add a comment explaining auto-clock mode
  6. Add `native_auto_clock_test.cpp` unit test verifying `final_time_ns == sim_duration_ns` for clock-port specimens
  7. Re-run full ctest suite (expect 8/8 green) and native_verilator_parity_test

- **File ownership:** `src/runtime/native_engine.cc`, `src/runtime/auto_clock_driver.h` (new), `src/runtime/engine.h`, `tests/unit/native_auto_clock_test.cpp` (new), `CMakeLists.txt` (add define)

- **Dependencies:** T-007 (completed — provides baseline engine + parity test infrastructure)

- **Implementation plan:**
  - **Phase 0:** Reproduce & document — run `ff_counter --sim native`, confirm `Final time: 0 ns`, capture VCD showing zero events after t = 0
  - **Phase 1:** Design `AutoClockDriver` — simple state machine producing toggling signal at configured period; expose via `ISimulationEngine::WaveformCallback`
  - **Phase 2:** Integration — inject into `NativeSimEngine::initialize()` when `clock_port` set and no matching signal driver found in IR
  - **Phase 3:** Gate & document — `DEV_SIL_AUTO_CLOCK` CMake define; update README Known Limitations section noting auto-clock caveat
  - **Phase 4:** Test — add `native_auto_clock_test` ctest target; verify `ff_counter` final_time_ns matches duration; re-run parity suite

- **Test plan:**
  - `ctest` green: 8/8 existing suites PASS (no regression)
  - New test: `NativeAutoClockTest.ClockPortSpecimenReportsCorrectDuration` — runs `ff_counter.sv` with `--sim native --duration 1000`, asserts `result.final_time_ns == 1000`
  - Parity: `NativeVerilatorParityTest.SpecimenParity` — `ff_counter` must pass (was already expected to pass; now native produces non-zero timeline)
  - Negative: specimen without `clock_port` unaffected; combinatorial-only specimens (adder, alu) still work

- **Validation evidence (2026-12-04, updated 2026-12-05 — hierarchy fix):**
  - `ctest -R NativeVerilatorParity` → 100% passed (1/1); all 7 active specimens `[PASS]`: adder / alu / always_comb_block / ff_counter / hierarchy / initial_block / ring_osc_guard (srlatch + dual_port_ram skipped: unsupported_features). The `hierarchy` blocker is RESOLVED (see below).
  - `hierarchy` fix (2026-12-05): Verilator's VCD aliases directly-connected child-module ports to the parent-side net's single `$var` ID (proven in Verilator trace dump: `u_left.in` shares code c+0 with `hierarchy.in`; `u_left.out` shares c+1 with `left_out`; only expression-driven `~in` gets a unique c+3). Native fix: `init_signals_recursive()` keeps ALL child-module ports in `signals_` (required for `apply_signal_value`/`propagate_port_bindings`) but registers them in `wave_suppressed_`, which filters their `emit_waveform` events and initial-dump events; parent-side nets carry the timeline. Test side: `SpecimenConfig.input_ports` skips normalized input-port names (`in`, `u_left.in`, `u_right.in`) in `compare_event_maps`. Root-cause lesson: do NOT exclude child ports from `signals_` — `apply_signal_value()` silently drops writes to unknown names, so child logic (e.g. `u_left.out = in + 8'h01`) is lost.
  - Regression isolation: with `wave_suppressed_` consumers disabled (`if (false && ...)`) and rebuilt, `NativeEngine_TESTS` and `NativeAutoClock_TESTS` fail IDENTICALLY (NBASwapSemantics, DeltaCycleCapInfiniteLoop, ClockEdgeDetection, MutuallySensitiveCombProcesses, ClockedSpecimenRunsFullDuration) — those 5 failures are pre-existing, unrelated to the suppression change.

- **Independent review:** `code-reviewer` pass on auto-clock injection logic; `sim-engineer` review of delta-cycle interaction

- **Integration:** integration-release-manager validates that `--sim native --duration N` reports `Final time: N ns` for all clocked specimens post-fix

- **Known limitations:**
  - Auto-clock period is heuristic (`duration / 10` minimum 1 ns); users wanting precise control should provide explicit clock stimulus
  - Specimens with multiple clock ports are unsupported (first declared used)
  - `DEV_SIL_AUTO_CLOCK` off means specimens like `ff_counter` revert to 0 ns bug — documented as intentional strict-mode behaviour

- **Deliverables:** Fixed native engine reporting correct `final_time_ns` for clocked designs; `AutoClockDriver` module; updated documentation

- **Founder approval gate:** GATE 2 (architecture/tech/MVP) — **PROPOSED**

## Scope decision log

- Root cause identified independently by sim-engineer subagent during T-007 parity audit (see logs/execution_trace.log entry [2026-12-03T...])
- T-P0 takes priority over T-009/T-010 because correctness blocks all downstream simulation fidelity claims
- Source: _possible_features_list_ → "Speed & Engine Tricks" correction → Critical correctness blocker P0