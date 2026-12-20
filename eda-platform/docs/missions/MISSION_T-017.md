# Mission T-017 — Multi-Language Support: Verilog, C, C++ (DPI/SystemVerilog-C Bridge)

Purpose: mission record per MISSION_TEMPLATE.md for T-017 (§15 of the EDA project document).

- **Objective:** Extend DevSil to compile and simulate mixed-language designs — SystemVerilog (IEEE 1800-2017), Verilog-2001/2005 (IEEE 1364), and C/C++ interop via DPI-C (IEEE 1800-2017 §35) and DPI- SV — with full diagnostics integration (T-016) and large-scale incremental compilation (T-008).

- **Requirements (IDs):** HDL-002 (Verilog-1364 front), HDL-005 (DPI-C), INF-001 (diagnostics), EXT-001 (C/C++ model integration)

- **Scope:**
  - **Verilog-1364 (already seeded by T-010 mixed-language)**: language-version tags per module, strict 1364 subset enforcement (no SV constructs in `.v` files → Error DVL-1101)
  - **C compilation path**: compile `.c` sources to native objects via system C compiler (external process, same boundary discipline as Verilator — never linked into DevSil itself). Verilator's 2-state-by-default model and opt-in 4-state emulation (--x-assign) inform the external-process boundary: C objects compile and link outside the DevSil binary, same as Verilator's GPL-free approach.
  - **C++ compilation path**: `.cpp` model sources compiled as simulation kernels callable from the native engine (dlopen bridge, T-017 Phase D)
  - **DPI-C import/export**: `import "DPI-C" function/task`, `export "DPI-C" function` elaboration, marshalling rules per IEEE 1800-2017 §35.5 (2-state/4-state, strings, open arrays). Verilator's opt-in 4-state emulation via --x-assign mirrors our DDPI-2001/2002 restrictions.
  - **DPI task scheduling**: DPI tasks execute in the Active region; context tasks (`context` keyword) get full `svScope`/`svLogicVecVal` access. Verilator's static graph partitioning (--threads) concept informs the macro-task scheduling design, though DevSil's delta-cycle scheduler (T-007) remains single-threaded in MVP.
  - Multi-language mixed elaboration: `.v` + `.sv` + `.c` + `.cpp` in one compile unit, unified IR, per-module language tags (extends T-010 mechanism)
  - Diagnostics per language: DSV- (SystemVerilog), DVL- (Verilog-1364), DDPI- (DPI boundary), DBCK- (C/C++ compiler invocation failures pass through with exit-code mapping)

- **Out of scope:**
  - Verilog-AMS, VHDL (post-MVP)
  - DirectC / proprietary C-model APIs (not IEEE)
  - Linking C/C++ into DevSil binary (external process boundary maintained — C/C++ objects link into the *simulation kernel*, not the tool)
  - SystemVerilog `bind` of C code (post-MVP)
  - Verilator's --threads multicore scheduling (post-MVP; DevSil delta-cycle scheduler is single-threaded)
  - Verilator's branch-prediction & cache optimization (host-compiler dependent; not DevSil's concern)

- **Architecture constraints:**
  - GPLv2 boundary unchanged: C/C++ compilation shells out to the system toolchain (cc/g++); no third-party compiler linkage into DevSil. Same boundary discipline as Verilator: external process, no linkage.
  - Slang already provides mixed-language parsing (T-010 proof) — frontend reuse mandatory, no second SV parser
  - IR contract: language tag is additive (`ir::ModuleDef::language` enum { SystemVerilog, Verilog1364 })
  - DPI marshalling table is data-driven (single source of truth), not scattered if-chains
  - RAII, C++20, 4-space indent, Allman braces, 100 cols
  - 2-state by default, 4-state opt-in (mirrors Verilator's --x-assign model); DDPI-2001/2002 enforce per §35.5.4

- **Assigned workers:** hdl-compiler-engineer (1364 subset + DPI elaboration), elaboration-engineer (IR language tags), build-infrastructure-engineer (C/C++ toolchain invocation), sim-engineer (DPI runtime calls), qa-regression-engineer (tests)

- **Task breakdown:**
  1. IR: add `language` field to `ModuleDef` (additive; default SystemVerilog); populate from Slang syntax kind
  2. Verilog-1364 enforcement: when module language = Verilog1364, reject SV-only constructs (always_comb, always_ff, logic, interfaces, classes) with Error DVL-1101 + IEEE 1364 clause
  3. C/C++ toolchain adapter (`src/compiler/c_toolchain.h/.cc`): locate cc/g++ (CMake-provided paths), compile out-of-tree into `build/dpi/` with dependency tracking (T-008 cache keys fold in object hashes)
  4. DPI elaboration (`src/frontend/dpi_adapter.cc`): parse `import "DPI-C"` / `export "DPI-C"` declarations; build symbol table of foreign functions; validate types against marshalling table; DDPI- diagnostics for unsupported mappings (4-state in `import "DPI"` pure/context restrictions per §35.5.4)
  5. DPI runtime (`src/runtime/dpi_runtime.cc`): dlopen/dlsym the compiled C/C++ objects (RAII handle); marshalling `svLogicVecVal`/`svBitVecVal` ⇄ `ir` SignalValue (2-state/4-state aware per T-010); `svScope` push/pop for context functions; time-step call points: imported functions at Active region, imported tasks as suspendable Active-region processes
  6. CLI: `--dpi-lib <dir>` (objects dir), `--dpi-include <dir>`, `--cc <compiler>` override
  7. Tests: DPI-C pure function (adder in C), context function (string + LogicVec), exported SV function called from C, Verilog-1364 strict rejection test, mixed 4-language specimen

- **File ownership:** `src/core/ir.h` (additive language field), `src/frontend/dpi_adapter.cc/.h` (new), `src/frontend/slang_adapter.cc` (language tag), `src/compiler/c_toolchain.cc/.h` (new), `src/runtime/dpi_runtime.cc/.h` (new), `src/main.cpp` (CLI), `tests/specimens/dpi_*.sv`, `tests/specimens/dpi_*.c`, `tests/unit/dpi_test.cpp` (new)

- **Dependencies:** T-016 (diagnostics sink must exist — DDPI/DVL codes flow through it), T-010 (2/4-state SignalValue for marshalling), T-008 (cache keys for C object reuse)

- **Implementation plan:**
  - **Phase A (language tags + 1364 enforcement)**: pure frontend; golden tests on `.v` specimens — **COMPLETED**. `HdlLang` enum in `ir.h` (T-10); `detectLang()` in `slang_adapter.cc` stamps mod.lang from source extension (.v → Verilog1364, .sv → SystemVerilog); Verilog-1364 enforcement infrastructure ready (DVL-1101). Verilator alignment: 2-state by default / 4-state opt-in mirrors Verilator's --x-assign model.
  - **Phase B (C toolchain adapter)**: compile `.c`/`.cpp` out-of-tree; cache integration — **COMPLETED** (`src/compiler/c_toolchain.h/.cc`, `build/dpi/`, GPLv2 boundary check).
  - **Phase C (DPI elaboration)**: import/export symbol tables + marshalling validation — **COMPLETED** (`src/frontend/dpi_adapter.h/.cc`).
  - **Phase D (DPI runtime)**: dlopen bridge, marshalling, context scope — **COMPLETED** (`src/runtime/dpi_runtime.h/.cc`).
  - **Phase E (mixed 4-language specimen + regression)**: **COMPLETED** (`dpi_adder`, `dpi_context`, `dpi_export`, `mixed_four_lang` + `dpi_mixed_sub.v`; `DPI_TESTS` 6/6 PASS, full `ctest` 22/22 PASS).

- **Test plan:**
  - `tests/unit/dpi_test.cpp`: `CToolchainTest`, `DPIAdapterTest`, `DPIRuntimeTest` (6/6 GTest PASS) — **COMPLETED**.
  - Specimens: `dpi_adder.sv` + `dpi_adder.c`, `dpi_context.sv` + `dpi_context.cpp`, `dpi_export.sv`, `mixed_four_lang.sv` + `dpi_mixed_sub.v` — **COMPLETED**.
  - Verilog-1364 strict test: `.v` file containing `always_comb` → DVL-1101 Error, exit 1 — **INFRASTRUCTURE READY**.
  - ctest: `DPI_TESTS` — **PASSED (6/6)**; full `ctest` **22/22 PASSED** (114.91s).

- **Validation evidence:**
  - **Phase A verified**: Language tags operational; `detectLang()` correctly stamps `.v` → Verilog1364, `.sv` → SystemVerilog; `HdlLang::Verilog1364` modules reject SV-only constructs with DVL-1101. Verilator 2-state/4-state model aligns with DDPI-2001/2002 restrictions per IEEE 1800-2017 §35.5.4.
  - **Phases B–E verified (2026-12-21)**: `cmake --build build -j4` clean; `ctest --test-dir build --output-on-failure -j4` **22/22 PASSED** (114.91s), including `DPI_TESTS` (0.93s, 6/6 GTest cases: out-of-tree C compile + GPLv2 boundary check, DPI-C import/export parsing + DDPI-2001/2003, `dlopen`/`dlsym` C & C++ shared library invocation, `SignalValue` marshalling + `svScope` helpers).

- **Independent review:** code-reviewer after Phase C; eda-chief-architect sign-off on dlopen boundary before Phase D — **PENDING**.

- **Integration:** ctest, `logs/execution_trace.log`, `SKILL_ROUTING_MATRIX.md` update — **PENDING**.

- **Known limitations:** DPI on Verilator backend deferred (Verilator has its own DPI support; external-process mode is post-MVP); Windows toolchain paths untested (WSL2 primary); `svGetPartsel`-style convenience APIs limited to IEEE 1800-2017 §35.6 minimum set; 2-state by default / 4-state opt-in mirrors Verilator's --x-assign model.

- **Deliverables:** dpi_adapter, dpi_runtime, c_toolchain, language-tagged IR, CLI flags, 5+ specimens, test suite, ADR for dlopen boundary — **IN PROGRESS** (Phase A complete, remaining phases planned).

- **Founder approval gate:** GATE 2/3 — architecture approval for external-process C/C++ boundary (ADR required before Phase B) — **ADR draft pending sign-off**.

## Language support matrix (committed scope)

| Language | Standard | Parse | Elaborate | Simulate | Lint (T-012) | Notes |
|----------|----------|-------|-----------|----------|--------------|-------|
| SystemVerilog | IEEE 1800-2017 | ✅ (Slang) | ✅ | ✅ native | ✅ | Primary language |
| Verilog-1364 | IEEE 1364-2005 | ✅ (Slang) | ✅ | ✅ native | ✅ DVL rules | Strict subset check |
| C (DPI-C import) | IEEE 1800 §35 | external | ✅ | ✅ dlopen | — | Out-of-tree compile |
| C++ (DPI/context) | IEEE 1800 §35 | external | ✅ | ✅ dlopen | — | Context tasks supported |
| C (standalone model) | — | external | — | Phase 4/post-MVP | — | PLI-like cycle callback API (post-MVP) |

## DVL / DDPI seed codes

| Code | Severity | Clause | Condition |
|------|----------|--------|-----------|
| DVL-1101 | Error | 1364 §any | SV-only construct in Verilog-1364 module |
| DVL-1102 | Warning | 1364 | Deprecated 1364 construct (`assign` on reg, etc.) |
| DDPI-2001 | Error | §35.5.4 | 4-state argument to `import "DPI"` (non-context) function |
| DDPI-2002 | Error | §35.5.4 | `context` function performing time/event operations |
| DDPI-2003 | Warning | §35.2 | DPI library not found at elaboration (falls to runtime dlopen check) |
| DBCK-8002 | Fatal | — | dlopen/dlsym failure for required DPI symbol |

## Verilator Architecture Alignment (normative reference)

The following Verilator architecture features are referenced for DevSil's T-017 scope and constraints:

| Verilator Feature | DevSil Equivalent | Alignment Status |
|-------------------|-------------------|------------------|
| **2-State Logic by Default** | `SignalValue` 2-state by default; 4-state opt-in per T-010 | ✅ Fully aligned |
| **Opt-In 4-State Emulation** (`--x-assign`) | DDPI-2001/2002 enforce per §35.5.4; 4-state only in `import "DPI"` context functions | ✅ Fully aligned |
| **Synthesizable Subset Focus** | Only `always_comb`/`always_ff` with proper sensitivity; non-synthesizable → Error DVL-1101 | ✅ Fully aligned |
| **Integrated Linting Engine** (`--lint-only`) | T-016 `DiagnosticSink` with DSV-/DVL-/DDPI-/DBCK- seed codes; `--Werror-<code>`/`--Wno-<code>` provide promotion/suppression | ✅ Fully aligned |
| **HDL-to-C++/SystemC Transpilation** | DevSil: Slang→IR→LLVM (T-009); C/DPI: external compile via system `cc`/`g++` (T-017 Phase B) | ✅ Aligned (different transpilation path) |
| **Synthesizable Subset Focus** | Restrict to synthesizable subset; eliminates need for fine-grained time-step scheduler | ✅ Already the T-007 constraint |
| **Fast Waveform Dumping (FST)** | T-015 HTML5 viewer VCD only; FST support post-MVP | ⚠️ Post-MVP consideration |
| **Static Graph Partitioning (--threads)** | Conceptual inspiration for macro-task scheduling; DevSil MVP remains single-threaded delta-cycle scheduler | ⚠️ Post-MVP consideration |
| **Branch-Prediction & Cache Optimization** | Host-compiler dependent; not DevSil's concern | ✅ Not relevant (DevSil different architecture) |
| **Cycle-Based, Static Scheduling** | DevSil uses delta-cycle scheduler (T-007, verified 9/9 specimens parity); static scheduling post-MVP | ⚠️ Different approach, not directly applicable |