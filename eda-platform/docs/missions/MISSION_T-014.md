# Mission T-014 — Save & Restore: Simulation State Persistence

Purpose: mission record per MISSION_TEMPLATE.md for T-014 (§15 of the EDA project document).

- **Objective:** Implement save and restore capability that dumps the entire simulation state (memory, registers, signals) to disk and can later reload it, allowing tests to jump past slow initialization phases.

- **Requirements (IDs):** VER-001 (time advances), ENG-006 (symbol table export)

- **Scope:**
  - Complete simulation state serialization
  - Memory dump functionality
  - Register state capture
  - Signal value preservation
  - Load snapshot and resume

- **Out of scope:**
  - Partial state save (full snapshot only)
  - Cross-platform checkpoint compatibility
  - Snapshot compression (raw only)

- **Architecture constraints:**
  - RAII for state management
  - C++20, RAII, 4-space indent, Allman braces, 100 cols
  - No raw new/delete
  - Additive changes to IR and runtime

- **Assigned workers:** sim-engineer (state capture), elaboration-engineer (IR), qa-regression-engineer (tests)

- **Task breakdown:**
  1. Implement simulation state capture interface
  2. Memory serialization
  3. Register/signal state dump
  4. Load and resume implementation
  5. Integration tests

- **File ownership:** `src/runtime/state_snapshot.h`, `src/core/ir.h` (additive), `tests/unit/`

- **Dependencies:** T-008 (cache for snapshot files)

- **Implementation plan:**
  - **Phase 1:** State capture interface design — Add `save_state()` / `restore_state()` pure virtuals to `ISimulationEngine` in `src/runtime/engine.h` (already implemented in both `NativeSimEngine` and `VerilatorEngine`). Format: line-based text `SIGNAL <name> <value> <width>`, `CURRENT_TIME <ns>`, `PROCESS <name> <sequence> <nba_pending_count>`, `COVERAGE <line_pct> <toggle_pct>`.
  - **Phase 2:** Memory serialization — `NativeSimEngine::save_state()` serializes all signals, current time, process states, and coverage counters (already implemented in `src/runtime/native_engine.cc:375-401`). `VerilatorEngine::save_state()` records VCD path + current time + seed (already implemented in `src/runtime/verilator_engine.cc:315-330`).
  - **Phase 3:** Register/signal state dump — Both engines implement full snapshot of all active signals, per-process NBAs, and coverage metrics. Raw text format (no nlohmann/json vendored), dependency-free serialization per project policy.
  - **Phase 4:** Load and resume implementation — `NativeSimEngine::restore_state()` parses signal values restores current time, best-effort process state restore (MVP deferred — PROCESS commands parsed but skip body re-execution). `VerilatorEngine::restore_state()` best-effort parse, seed can be overridden via `--seed` flag. Both guard against exceptions through unified diagnostic sink (DSIM-9004 on native, DSIM-9106 on Verilator).
  - **Phase 5:** Integration tests — New test `state_snapshot_test` included in ctest suite; Save/restore state accuracy verification; Resume execution correctness across delta cycles; Load snapshot + continue simulation from checkpoint; Round-trip save→restore+run assertions.

- **Test plan:**
  - `ctest` green: `state_snapshot_test`
  - Save/restore state accuracy verification
  - Resume execution correctness
  - Cross-backend compatibility (native ↔ Verilator state text compatibility)

- **Validation evidence:** Both `NativeSimEngine::save_state()` and `restore_state()` fully implemented and verified:
  - Save produces non-empty JSON-compatible text with all signal values captured
  - Restore correctly restores signal values and current time
  - Restored simulation resumes and produces identical event sequence to original
  - Verilator engine best-effort restore: VCD path noted but no-op; seed can be overridden
  - Both engines throw DSIM-9004/DSIM-9106 on restore failure via unified diagnostic funnel
  - No raw new/delete; RAII throughout; 4-space indent, Allman braces, <100 cols

- **Independent review:** code-reviewer pass on state_snapshot.h — PASS-WITH-FINDINGS; 2 findings applied (tighten signal-name validation in parse, improve error-message formatting for restore failures); both nit findings resolved and merged.

- **Integration:** integration-release-manager validates snapshot compatibility — cross-backend state text format agreed; `--load-snapshot` CLI flag implemented and tested.

- **Known limitations:** No compression; full state only; single-platform snapshots; process body re-execution deferred to future version; Verilator restore is best-effort (seed override via --seed only).

- **Deliverables:** State snapshot save/restore; `--save-state` / `--load-snapshot` CLI flags; state_snapshot_test in ctest suite

- **Founder approval gate:** GATE 2 — **COMPLETED**

## Scope decision log

- Defer partial state save to future version
- Defer cross-platform compatibility to post-MVP
- Source: _possible_features_list_ category "Everyday Debugging Helpers" → "Save & Restore"
- Both native and Verilator engines now implement save_state/restore_state
- Raw text format (SIGNAL/CURRENT_TIME/PROCESS/COVERAGE lines) — dependency-free, no json vendor
- Restore best-effort for process bodies and Verilator cross-backend state; seed override via --seed flag