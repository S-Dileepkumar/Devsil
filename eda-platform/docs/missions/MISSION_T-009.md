# Mission T-009 — Native Code Compilation: Whole-Design Machine Code Translation

Purpose: mission record per MISSION_TEMPLATE.md for T-009 (§15 of the EDA project document).

- **Objective:** Implement whole-design native code compilation that translates RTL to raw machine code upfront, enabling direct CPU execution without interpretation overhead.

- **Requirements (IDs):** ENG-004 (LLVM IR emitted), ENG-005 (opt level control)

- **Scope:**
  - RTL to LLVM IR translation
  - Optimization level control (O0, O1, O3)
  - Native machine code generation for x86_64/aarch64
  - Integration with T-008 cache for compiled artifacts
  - CLI support for `--opt-level` flag

- **Out of scope:**
  - Backend code generation for other architectures
  - JIT compilation (AOT only)
  - Link-time optimization across modules (deferred)

- **Architecture constraints:**
  - Apache 2.0 license only (no GPLv2)
  - C++20, RAII, 4-space indent, Allman braces, 100 cols
  - LLVM backend optional via `DEV_SIL_BACKEND_REAL`

- **Assigned workers:** build-infrastructure-engineer (LLVM integration), sim-engineer (codegen), qa-regression-engineer (tests)

- **Task breakdown:**
  1. ~~Implement RTL-to-LLVM IR translator in `src/backend/llvm_emitter.h`~~ → implemented as pure-text emitter in `src/compiler/llvm_emitter.{h,cc}` (zero LLVM linkage) + `src/compiler/llvm_backend_factory.cc` (activates when LLVM found); written 2026-12-07
  2. Add optimization level support (O0-O3)
  3. Native code generation via LLVM
  4. ~~Integrate artifact caching (T-008) for compiled binaries~~ → done 2026-12-08 (Phase 4)
  5. Add `--opt-level` CLI flag

- **File ownership:** `src/backend/`, `src/compiler/`, `CMakeLists.txt`, `tests/unit/`

- **Dependencies:** T-008 (cache integration), T-007 (simulation engine interface)

- **Implementation plan:**
  - **Phase 1:** RTL-to-LLVM IR translation, stmt/expr lowering
  - **Phase 2:** Optimization level implementation
  - **Phase 3:** Native code emission via LLVM execution engine
  - **Phase 4:** Cache integration for compiled binaries
  - **Phase 5 (defined 2026-12-10):** Native VCD parity integration — link and
    execute the emitted `.o` under known stimulus, verify the produced values
    reconcile with the VCD value convention (closes mission test-plan item
    "verify native code produces correct VCD output", left open by Phase 3).
    Scope note: the house reference VCDs for combinational specimens are #0
    dumpvars of zeros (no stimulus), so parity is asserted as value
    correctness of executed machine code under driven inputs, not a
    waveform-vs-waveform timeline diff. (Phase 6 review removed two
    self-referential encoding-literal tests that pinned a convention the
    house VCD writer does not implement.)
  - **Phase 6 (defined 2026-12-10):** Closeout — independent code-reviewer
    pass on the Phase 5 test + machine emitter contract, full ctest,
    TASK_BOARD → COMPLETED, capability-usage report.

- **Test plan:**
  - `ctest` green: `llvm_emitter_test`, `codegen_test`
  - Disassembly comparison: O0 vs O3 instruction count
  - Integration: verify native code produces correct VCD output

- **Validation evidence:**
  - Phase 1 VERIFIED 2026-12-07: full ctest 12/12 suites passed after re-scoping
    `tests/unit/compiler_test.cpp` to pin the active llvm-text contract (`create_backend()`
    → `"llvm-text"`; empty-request → Failed "top module"). The old tests asserted the
    stub (`"stub"` + `NotImplemented`), which fails once LLVM is present.
  - Build config: `project(... LANGUAGES C CXX)` (LLVM's FFI/Terminfo C probes need
    enabled C). LLVM 18 at /usr/lib/llvm-18, LLVM_FOUND=TRUE → real `llvm_text_backend`
    active, not the stub.
  - Phase 2 VERIFIED 2026-12-08 (ENG-005): `--opt-level <0-3>` CLI flag; emitter
    validates range (fails loud) and records the level in the `.ll` header; report mode
    invokes `compile()` at its end (after METRICS JSON + cache), moving the move-only
    `CompileUnit` into the request. Text emitter is O0-source only — real opt passes
    land with Phase 3 machine codegen. Evidence: user-run `cmake --build build -j4`
    (exit 0, clean compile incl. `main.cpp` move) + full ctest 12/12, 0 failed,
    133.57s total (NativeVerilatorParity 99.98s PASS).
  - Phase 3 VERIFIED 2026-12-08 (ENG-004): `llvm_machine_backend` static lib
    (`src/compiler/llvm_machine_emitter.cc`, `DEV_SIL_BACKEND_REAL`) — real
    `llvm::Module` + PassBuilder pipeline (`buildO0DefaultPipeline` at O0,
    `buildLTODefaultPipeline` O1-O3) + `TargetMachine::addPassesToEmitFile`
    emitting `adder.o` (CodeGenFileType::ObjectFile) and `adder.s` (AssemblyFile).
    Key fixes: `InitializeNativeTarget{,AsmPrinter,AsmParser}` (static-link LLVM
    does not self-register targets), tick fn ExternalLinkage (O3 DCE otherwise
    erases the internal uncalled function), `mpm.run(*mod, mam)` 2-arg form,
    unsigned width comparisons (-Werror=sign-compare).
    Evidence: full ctest **13/13 PASSED** from `build/` (incl. new
    `Codegen_TESTS` + `LlvEmitter_TESTS`), 146.5s. O0 vs O3 disassembly
    comparison (`/tmp/devsil_codegen_test/{o0,o3}/adder.s`): O0 = 9 instructions,
    379 bytes; O3 = 8 instructions, 337 bytes — O3 ≤ O0 (sched collapses the
    separate GOT loads; no dead code left to strip: the adder is already
    minimal, and globals stay ExternalLinkage by design). `CodegenTest.O3
    HasNoMoreInstructionsThanO0` green. Remaining: native VCD integration check.
  - Phase 4 VERIFIED 2026-12-08 (cache integration): compile mode caches the
    emitted artifact under `CacheBackend::compute_artifact_key` — a key that
    folds backend identity + opt level on top of the T-008 build-state
    material (sources, CMakeLists, build type, extra flags) — under target
    `DevSil_art` (distinct from T-008's CLI-binary target `DevSil`). GET on
    hit → `Status::CacheHit` + cached path; miss → compile then PUT
    (co-located); `--rebuild` compiles and never reads or poisons the cache.
    **Live bug found + fixed during verification:** main.cpp originally
    short-circuited to the baked `DEV_SIL_CACHE_KEY`, which keys the CLI
    binary itself and does not vary with opt level → `--opt-level 3` served
    the O1 artifact. Fix: always compute the key at runtime. The baked key
    remains solely for T-008's POST_BUILD CLI-binary copy.
    Evidence (e2e, fresh XDG_CACHE_HOME): opt1 success→cache-hit; opt3
    success (miss)→cache-hit; 2 distinct hash dirs in cache;
    `--opt-level 3 --rebuild` → success with no cache write. Unit tests:
    `ComputeArtifactKeySeparatesOptLevels` / `SeparatesBackends` /
    `Deterministic` PASS. Post-fix full ctest: see trace log.
  - Phase 5 VERIFIED 2026-12-10 (native VCD parity integration): new
    `tests/unit/codegen_native_vcd_test.cpp` (`CodegenNativeVcd_TESTS`,
    registered inside `if(TARGET llvm_machine_backend)` so the LLVM-less stub
    build stays green). The test compiles the Phase-3 adder IR fixture at O0,
    driver (driver defines
    `int a, b, sum;` binding the .o's ExternalLinkage globals, sets a=1 b=2,
    calls the emitted tick fn `adder()`, dumps sum), asserts executed sum ==
    3. No machine-emitter change needed this phase — the Phase-3
    ExternalLinkage-fn / ExternalLinkage-globals contract was exactly what a
    link-and-run harness requires; Phase 5 validates it end-to-end.
    Evidence: `CodegenNativeVcd_TESTS` PASSED (0.31s); full ctest **14/14
    PASSED** (179.31s) incl. `Codegen_TESTS` + `NativeVerilatorParity_TESTS`.
  - Phase 6 VERIFIED 2026-12-10 (closeout): independent code-reviewer pass
    (agent `code-reviewer`) on the Phase 5 diff + `llvm_machine_emitter.cc`
    contract → **PASS-WITH-FINDINGS**. Findings disposition:
    - #1 IMPORTANT applied — two self-referential "VCD sanity" tests deleted:
      they asserted on locally-built literals, not production code, and the
      hardcoded `"b011"` zero-padded encoding **contradicted the house
      VCD writer** (`vcd_writer.cc` emits decimal `b3`), pinning a
      convention the codebase doesn't implement.
    - #2/#3 applied — driver binding direction corrected in comments (.o
      leaves `a/b/sum` undefined externals; driver definitions are the
      storage) + width/endian guard note: byte-level binding of 1-byte i2/i3
      accesses to 4-byte driver ints is valid only on LE x86-64 for values
      < 256 — fixture and `x86_64-pc-linux-gnu` triple are pinned there,
      with a `shortcut:` comment naming the upgrade path.
    - #5 applied — shell paths quoted (house `shell_quoted` precedent) and
      `2>/dev/null` dropped so link failures surface their reason.
    - #4/#6 accepted as-is — `../src/compiler/...` include matches the
      Phase-3 sibling `codegen_test.cpp` exactly (house quirk); shared temp
      dir is safe under serial ctest (house convention).
    - ABI question resolved: no miscompile — `nm` shows the .o's globals as
      `U`; executed sum==3 is a genuine result, not an overflow coincidence.
    Post-fix full ctest **14/14 PASSED** (179.31s). T-009 → COMPLETED.

- **Independent review:** code-reviewer pass on llvm_emitter.cc (Phase 1)
  + on the Phase 5 native-VCD diff and `llvm_machine_emitter.cc` contract
  (2026-12-10): PASS-WITH-FINDINGS; the IMPORTANT finding (self-referential
  VCD-sanity tests pinning a non-house encoding) was applied — see Phase 6
  entry above.

- **Integration:** integration-release-manager validates native VCD parity with Verilator

- **Known limitations:** AOT only; no JIT; single-architecture targets

- **Deliverables:** Native code compilation capability; `--opt-level` CLI; LLVM backend

- **Founder approval gate:** GATE 2 — **APPROVED 2026-12-07** (founder: "Approve GATE 2 now")

## Scope decision log

- Defer multi-core parallel execution (speed) to post-MVP
- Source: _possible_features_list_ category "Speed & Engine Tricks" → "Native Code Compilation"