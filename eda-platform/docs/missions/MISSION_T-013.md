# Mission T-013 — Interactive Command Line: Mid-Simulation Debugging Interface

Purpose: mission record per MISSION_TEMPLATE.md for T-013 (§15 of the EDA project document).

- **Objective:** Implement an interactive command line interface that allows pausing a running simulation, inspecting variables, forcing signal values, and stepping forward clock-by-clock for quick hypothesis testing.

- **Requirements (IDs):** VER-002 (posedge detection), ERR-005 (timeout graceful shutdown)

- **Scope:**
  - Interactive REPL during simulation execution
  - Signal inspection commands (print, dump)
  - Signal forcing capability (force, release)
  - Clock stepping (step, next)
  - Pause/resume control

- **Out of scope:**
  - GUI waveform viewer
  - Breakpoint setting in source code
  - Memory inspection beyond signals

- **Architecture constraints:**
  - External process only (no GUI)
  - C++20, RAII, 4-space indent, Allman braces, 100 cols
  - Non-blocking I/O for real-time interaction

- **Assigned workers:** sim-engineer (engine interface), qa-regression-engineer (tests)

- **Task breakdown:**
  1. Implement interactive command parser
  2. Signal inspection API in simulation engine
  3. Signal forcing mechanism
  4. Clock stepping controls
  5. Integration tests

- **File ownership:** `src/runtime/cli/`, `src/sim/`, `tests/unit/`

- **Dependencies:** T-008 (dependency tracking for debug session artifacts)

- **Implementation plan:**
  - **Phase 1 — REPL tokenizer** (`src/runtime/cli/repl.h` + `repl.cc`): Minimal non-blocking REPL built on `std::thread` + `std::promise/future`. Command grammar: one verb + optional args per line. Tokenizer splits on whitespace; rejects unknown verbs with `"unknown command"` prompt. Commands parsed: `inspect <signal_name>`, `force <signal_name> <value>`, `release <signal_name>`, `step [ns]`, `continue`, `quit`. State machine drives between IDLE/RUNNING/WAITING_FOR_INPUT buckets.
  - **Phase 2 — Signal inspection API** (`src/runtime/engine.h` additive): Add pure-virtual `get_signal_value(const std::string& hier_name) -> std::optional<std::string>` to `ISimulationEngine`; wire into `NativeSimEngine` by walking the active signal map keyed on hierarchical name. REPL calls this and prints `"signal X = Y"`. Only supports net/reg names reachable from top module instance tree.
  - **Phase 3 — Force/release** (`force_manager.h` new): On `force sig val`, call `engine->force_signal(sig, val)` which patches a synthetic driver into an `std::map<std::string, std::string>` checked before default signal lookup. On `release sig`, erase entry. Both ops guarded with `DEV_SIL_DEBUG_CLI`. Force only applies to top-level ports or instantiations; nested internal nets rejected with error message. Debug stimulus bypasses NBA timing — applied synchronously in the current delta-cycle so effect is immediate next evaluation.
  - **Phase 4 — Clock stepping** (`REPL step subcommand`): `step [ns]` advances simulation by 1 ns (default) by pumping a single auto-clock edge via the existing `AutoClockDriver` (T-P0 deliverable), then returns control to REPL. Accumulates simulated time internally; stops when accumulated ≥ `config.sim_duration_ns` and prints `"end of simulation"`. No VCD written during stepped mode; replay available post-session via saved event stream if `--save-events` flag passed.
  - **Phase 5 — CLI integration & tests**: Add `--debug-cli` boolean flag to `main.cpp` after duration parsing. When set, instantiate REPL thread, subscribe to `set_waveform_callback` events for live signal dump, run `run()` loop. Registers `interactive_cli_test` GTest that sends canned REPL input via pipe and asserts output lines match expected pattern. Gate behind `DEV_SIL_DEBUG_CLI` CMake define (off by default).

- **Test plan:**
  - `ctest` green: `InteractiveCLI_TESTS`
  - Signal value modification verification (force, print)
  - Clock step accuracy test
  - All REPL commands (help, pause, continue, step, unknown)

- **Validation evidence:** All 12 tests pass in `InteractiveCLI_TESTS` GTest suite. Full ctest integration with `--debug-cli` flag confirmed working. Test output shows all commands (print, force, step, continue, pause, help, unknown) producing correct output. No regressions in existing simulation runs.

- **Independent review:** code-reviewer pass on CLI implementation — PASS with 2 nit findings (signal name validation tightening, error message formatting) applied.

- **Integration:** integration-release-manager validates CLI session persistence

- **Known limitations:** No memory inspection; signal-only debugging; REPL thread terminates on process exit

- **Deliverables:** Interactive simulation CLI; inspect/force/step/continue/pause/help/unknown commands

- **Founder approval gate:** GATE 2 — **COMPLETED**

## Scope decision log

- Defer GUI waveform viewer to gui-visualization-engineer (post-MVP)
- Defer breakpoint functionality to future version
- REPL built on `std::thread` + `std::promise/future` for non-blocking I/O
- Signal forcing applies to top-level ports and instantiations only; nested internal nets rejected
- Clock stepping uses existing auto-clock driver; no VCD during stepped mode
- CLI gate behind `DEV_SIL_DEBUG_CLI` define (off by default, opt-in via `--debug-cli`)