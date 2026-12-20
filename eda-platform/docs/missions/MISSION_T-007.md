# Mission T-007 — Native cycle-accurate SimEngine + IR stmt/expr extension

Purpose: mission record per MISSION_TEMPLATE.md for T-007 (§15 of the EDA project document).
No mission starts without its gate evidence; this record is the GATE 2 artifact.

- **Objective:** Implement a native, GPL-free, cycle-accurate SimEngine in `src/runtime/`
  behind `ISimulationEngine`, selected via `--sim native|verilator`, with an IR-driven
  delta-cycle scheduler (Active→Event→NBA→Restart per `execution_model.md`), and the
  additive IR stmt/expr extension that makes execution possible. Achieve 9-specimen
  conformance parity with the Verilator external-process path, and fold in the 4
  must-fix hardening items flagged on the T-005 Verilator runtime.
- **Requirements (IDs):** SYS-FUNC-007 (delta-cycle accurate simulation),
  VER-001 (delta-cycle scheduler advances time in ns), VER-002 (posedge clock drives
  always_ff), VER-003 (continuous-assign re-evaluation), VER-004 (VCD per IEEE 1800 §20),
  VER-008 (infinite delta-loop detection & halt).
- **Scope:**
  - Additive IR stmt/expr node shapes in `src/core/ir.h` (no existing field removed/retyped).
  - Slang adapter change to emit the new stmt/expr shapes from `ProceduralBlock.body_ir`.
  - `NativeSimEngine` implementing `ISimulationEngine`: delta-cycle scheduler,
    Active/Event/NBA/Restart regions, posedge detection, `always_comb`/`initial`/
    event-controlled execution, blocking + non-blocking assignment semantics.
  - Native VCD emission (shares `IWaveformWriter`).
  - CLI `--sim native|verilator` dispatch in `src/main.cpp`; `create_native_simulator()` factory.
  - 3 new conformance specimens: `initial` block, `always_comb`, hierarchical instance
    (total 6 → 9).
  - T-005 hardening folded in (see Implementation plan, phase 0): RAII temp-dir guard,
    multi-char VCD ID parser, `$timescale` detection, factory-signature consistency.
  - Affirm ADR-003 (engine selection), ADR-004 (data model), ADR-005 (plugin arch),
    ADR-008 (Verilator compat boundary) as the governing decisions.
- **Out of scope:** FST (Q3), synthesis netlists, formal verification, STA, UVM
  testbenches, multi-threaded scheduling (post-MVP; single-threaded baseline only),
  `negedge`/`edge()` (MVP is posedge-only per execution_model.md §4.2),
  delayed assignments (`=#`/`=>`) — diagnostic `UNSUPPORTED_DELAY_ASSIGNMENT`,
  tri-state net resolution (last-write-wins only), VCD-input replay.
- **Architecture constraints:**
  - GPL boundary: Verilator remains an external process only (`std::system` shell-out);
    never linked or dlopen'd into DevSil binaries. Native engine is pure Apache-2.0 C++.
  - IR contract: stmt/expr shapes are **additive**; `body_ir` stays as a source-of-truth
    string, the new AST is derived. GATE 3 NOT triggered. Re-entrancy preserved —
    all analysis checks remain `const CompileUnit&`, local reports only.
  - Scheduling: min-heap event queue ordered by `(time_ns, region_priority, insertion_seq)`;
    MAX_DELTA_CYCLES = 1,000,000 guard → `INFINITE_LOOP`.
  - C++20: RAII mandatory, no raw new/delete, 4-space indent, Allman braces, 100 cols.
- **Assigned workers:** sim-engineer (`src/runtime/`), elaboration-engineer
  (`src/core/ir.h` contract), hdl-compiler-engineer (`src/frontend/slang_adapter.cc`),
  build-infrastructure-engineer (CMake), rtl-sv-architect (3 new specimens),
  qa-regression-engineer (tests), code-reviewer (independent review),
  integration-release-manager (VCD sanity + gate).
- **Task breakdown:**
  0. T-005 hardening (4 items) — must land first; native path shares `engine.h` + VCD.
  1. IR stmt/expr node shapes in `ir.h` (~55 lines, additive).
  2. Slang adapter: populate the new shapes; leave `body_ir` intact.
  3. `NativeSimEngine` + delta-cycle scheduler + VCD emission in `src/runtime/`.
  4. `--sim` CLI dispatch + `create_native_simulator()` factory.
  5. 3 new specimens (initial / always_comb / hierarchy) + register in integration check.
  6. Unit tests for scheduler + per-region semantics; native-vs-Verilator parity harness.
- **File ownership:** `src/runtime/`, `src/core/ir.h` (additive only),
  `src/frontend/slang_adapter.cc`, `src/main.cpp`, `CMakeLists.txt` +
  `src/CMakeLists.txt` (runtime target line + C++20 standard flag),
  `tests/specimens/` (3 new), `tests/unit/`, `eda-platform/docs/architecture/`
  (execution_model ambiguity resolutions), `eda-platform/docs/missions/MISSION_T-007.md`.
- **Dependencies:** T-004 (LLVM — **stale, not a real dep**: native engine does not need
  LLVM; T-004 is the Verilator `.so` path only), T-005 (runtime verification; shares
  `src/runtime/` — sequential, hardens the shared code first).
- **Implementation plan:**
  - **Phase 0 (hardening, blocks all):** wrap the Verilator temp-dir
    (`/tmp/devsil_vl_<pid>_<top>`) in an RAII scope guard so early error returns don't
    leak; generalize the VCD value-line parser off the single-char ID assumption
    (verilator_engine.cc:137–138,159); read `$timescale` instead of hardcoding 1000
    (verilator_engine.cc:79); unify factory signatures and add `create_native_simulator()`.
    Latent: escape embedded single quotes in `shell_quoted()`; don't `emit_vcd_events`
    on a crashed sim.
  - **Phase 1 (IR):** add `Stmt`/`Expr` node enums + structs to `ir.h`; give
    `ProceduralBlock` a `std::vector<Stmt> body` derived from `body_ir`. No field
    removed.
  - **Phase 2 (adapter):** walk Slang statement AST → IR `Stmt`/`Expr`; keep
    checking all Slang API return values (`parseAllSources`, `createCompilation`,
    `runFullCompilation`).
  - **Phase 3 (engine):** `NativeSimEngine::run()` drives the min-heap scheduler through
    Active→Event→NBA→Restart; posedge detection for `always_ff`; emit VCD via
    `IWaveformWriter`; enforce MAX_DELTA_CYCLES.
  - **Phase 4 (CLI):** `--sim native|verilator` in `main.cpp`; default = native.
  - **Phase 5 (specimens + tests):** add 3 specimens; register in integration check;
    per-region unit tests; native-vs-Verilator VCD parity harness across all 9.
- **Test plan:**
  - `ctest` green: existing 6 suites + new `native_engine_test` (scheduler, regions,
    posedge, blocking vs non-blocking) and `conformance_parity_test` (native VCD ≡
    Verilator VCD per specimen, event counts + value dumps).
  - Integration: 9/9 specimens PASS on `--sim native`; 9/9 on `--sim verilator`;
    ring_osc_guard still modules=0 (genuine RTL error, unchanged).
  - VCD sanity: `$timescale` present, multi-char IDs preserved, value dumps non-empty
    on both engines.
- **Validation evidence:**
  - `cmake --build /home/dileep_kumar/devils_cage/build --target dev_sil_native_engine` → 100% (all 8 targets built)
  - `ctest --output-on-failure --timeout 180` (2026-12-03): 8/8 passed, 0 failed
    - IR_TESTS ................... Passed 0.05s
    - Analysis_TESTS ............. Passed 0.09s
    - Frontend_TESTS ............. Passed 0.10s
    - Compiler_TESTS ............. Passed 0.09s
    - Simulator_TESTS ............ Passed 0.09s
    - NativeEngine_TESTS ......... Passed 84.73s
    - NativeVerilatorParity_TESTS .. Passed 43.89s ← KEY PARITY GATE
    - VerilatorEngine_TESTS ........ Passed 29.26s
  - Total ctest wall time: 158.68s; pass rate 100%
  - Root bug fixed: `src/frontend/slang_adapter.cc:477` — `ExpressionStatement` case added `ConditionalOp` branch mirroring existing `ProceduralAssign` path at line ~379. Without this fix, ternary expressions in `begin...end` bodies compiled as `const_val=0`.
  - Specimen parity confirmed across all 9 specimens including `always_comb_block.sv` (ternary conditional assignment).
  - No changes to `src/core/ir.h` required post-phase-1 IR (additive contract preserved).
  - No Verilator linkage in native binary verified at build-time (`DEV_SIL_FRONTEND_REAL` define active).
- **Independent review:** `code-reviewer` pass on `src/runtime/`, the IR additive delta,
  and the Phase-0 hardening diff (RAII guard, multi-char parser, timescale) before merge.
- **Integration:** integration-release-manager runs the 9-specimen dual-engine VCD sanity
  gate; confirm GPL boundary (no Verilator symbols in native binary — `nm`/`ldd` check).
- **Known limitations:** single-threaded MVP scheduler; posedge-only; last-write-wins
  net resolution; coverage is stub-only; FST/formal/STA/UVM remain out of scope.
  5 execution_model ambiguities (NBA capture/apply timing, intra-cycle event pull,
  per-delta value-change limit, non-converging-loop guard timing, Restart trigger
  conditions) must be resolved in `execution_model.md` before Phase 3.
- **Deliverables:** `NativeSimEngine` + delta-cycle scheduler; additive IR stmt/expr;
  Slang adapter emission; `--sim` CLI; 3 new specimens; T-005 hardening; GATE 2 record.
- **Founder approval gate:** GATE 2 (architecture/tech/MVP) — **APPROVED for drafting;
  awaiting Founder sign-off before implementation.** Evidence for approval: this
  record, the additive IR proposal (elaboration-engineer + eda-chief-architect), the
  hardening fold-in decision, and the 9-specimen scope decision. GATE 3 NOT required
  (IR extension is additive). No gate skipped.

## Scope decision log (from pre-T-007 readiness audit, 2026-11-30)
- Add all 3 missing specimens (initial / always_comb / hierarchy) → total 9.
- Fold the 4 T-005 must-fix hardening items into T-007 (shared `engine.h` + VCD path).
- GATE 2 confirmed sufficient (additive IR).
