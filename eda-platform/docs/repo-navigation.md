# DevSil — Repo Navigation

Map of the whole repository: what lives where, and which file to open first
for a given question. Root: `/home/dileep_kumar/devils_cage`.

## 1. Where things live (one line each)

| Path | What it is |
|---|---|
| `CMakeLists.txt` | Build root: finds Slang/LLVM (quiet), wires dep-status, includes `cmake/`, adds `src/` + `tests/` |
| `vcpkg.json` | vcpkg manifest (slang, llvm) — alternate install route |
| `README.md` | User-facing docs: architecture, CLI, quick start |
| `CLAUDE.md` | Agent-facing project policy (capability orchestration, constraints) |
| `src/` | Product source (C++20) |
| `tests/` | GTest suites + SV specimens + tool scripts |
| `cmake/` | Build helpers: `FindSlang.cmake`, `Sanitizers.cmake`, `Coverage.cmake`, `devsil_cache.cmake` (T-008), `CompilerWarnings.cmake` |
| `scripts/` | Dev scripts: `build.sh`, `integration_check.sh`, `enable_verilator5.sh`, `manual_check.py` |
| `third_party/` | `googletest/` (vendored), `slang-install/` (Slang prefix), `slang-master/`, `slang-build/` (build trees — don't edit), `llvm` goes via system/vcpkg |
| `eda-platform/docs/` | All management + architecture + missions docs |
| `logs/` | `execution_trace.log` (append-only action log) |
| `bin/`, `lib/`, `build*/`, `obj_dir/`, `a.out`, `CMakeFiles/`, `Testing/` | Build artifacts (top-level ones are stale in-tree builds; use `build/` via CMake) |
| `Claude_EDA_DV_Knowledge_Base/` | Numbered EDA topic briefs (01..13) + `knowledge.sqlite` index |
| `textbook_ref/` | Compiler/HDL textbook PDFs |
| `graphify-out/` | Knowledge-graph export (query with `/graphify`) |
| `.claude/rules/` | `cpp-standards.md`, `general.md` (standing constraints) |
| `.claude/agents/` | Role agents: sim-engineer, hdl-compiler-engineer, qa-regression-engineer, eda-chief-architect, … |
| `.claude/skills/invent-technique/` | House skill: prove reuse-impossible before hand-rolling a DSA/technique |
| `_possible_features_list_`, `possible_files_needed`, `docs/` (root-level HTML), `DartConfiguration.tcl`, `*.tar.zst`, `*.deb` | Noise / leftovers — ignore |

## 2. Product source (`src/`)

```
src/
├── main.cpp                    CLI entry (builds bin `DevSil`)
├── core/
│   ├── ir.h                    ★ IR CONTRACT — Expr/Stmt/IRModule/PortDef. Do not break.
│   ├── analysis.{h,cc}        structural analysis passes
│   └── engine/                 native delta-cycle scheduler + re-entrancy checks
│       engine.{h,cc}  check.h  checks.cc
├── frontend/
│   ├── adapter.h               IFrontendAdapter interface
│   ├── slang_adapter.cc        real SV→IR via Slang (DEV_SIL_FRONTEND_REAL)
│   └── stub_frontend.cc       fallback (DEV_SIL_FRONTEND_STUB)
├── compiler/
│   ├── backend.h               ★ IBackendEmitter, CompileRequest/Response, CompileOptions
│   ├── stub_backend.cc         no-LLVM fallback (DEV_SIL_BACKEND_STUB)
│   ├── llvm_emitter.{h,cc}    T-009 Phase 1 target (RTL→LLVM-IR text) — IN PROGRESS
│   ├── cache.h                 T-008 rebuild cache (SHA-256 via OpenSSL or stub)
│   ├── dependency_analyzer.h   what changed → what rebuilds
│   └── sha256_utils.h
└── runtime/
    ├── simulator.cc            orchestration
    ├── native_engine.cc        native event-loop simulation
    ├── verilator_engine.cc     external-process Verilator (GPL boundary)
    ├── auto_clock_driver.h     clock injection
    ├── vcd_writer.cc / vcd_parser.h   VCD in/out
    └── waveform.h              VCD DOM
```

**Open order when debugging a pipeline bug**: `main.cpp` → frontend →
`core/ir.h` (what the IR says) → `core/engine` (native) or `runtime/verilator_engine.cc`
(parity) → `runtime/vcd_writer.cc` (output).

## 3. Tests (`tests/`)

| Suite | File | Covers |
|---|---|---|
| IR contract | `unit/ir_test.cpp` | `ir.h` stability |
| Analysis | `unit/analysis_test.cpp` | structural passes |
| Frontend | `unit/frontend_test.cpp` | SV→IR mapping (stub when no Slang) |
| Compiler/cache | `unit/compiler_test.cpp`, `cache_test.cpp`, `dependency_analyzer_test.cpp` | T-008 |
| **LLVM emitter** | `unit/llvm_emitter_test.cpp` | T-009 Phase 1 (RED, written first) |
| Native engine | `unit/native_engine_test.cpp`, `native_auto_clock_test.cpp` | scheduler, auto-clock |
| Verilator parity | `unit/native_verilator_parity_test.cpp` + `native_verilator_parity_test/` | VCD equivalence (skips without Verilator) |
| Simulator | `unit/simulator_test.cpp` | end-to-end |
| Specimens | `specimens/*.sv` (+ matching `.vcd`) | adder, alu, ff_counter, dual_port_ram, hierarchy, srlatch, … |
| Tools | `tools/` | one-off dumps (`dump_ir.cpp` etc.), `regress.py` |

## 4. Docs (`eda-platform/docs/`)

- **Start here:** `README.md` (overview) → `missions/` (current work).
- `missions/MISSION_T-006..T-014, MISSION_T-P0, MISSION_T-FST` — one file per mission,
  each with its Founder gate. `MISSION_TEMPLATE.md` is the format.
- `management/TASK_BOARD.md` — status of every mission; `WORK_LOG.md`; `TEAM_STATUS.md`;
  `SKILL_ROUTING_MATRIX.md` + `CAPABILITY_INVENTORY.md` + `CAPABILITY_USAGE_POLICY.md`
  (which skills/agents to use when).
- `architecture/` — `system_architecture.md`, `component_architecture.md`,
  `data_model.md`, `execution_model.md`, `engine_integration.md`.
- `roadmap/` — `llvm-install-plan.md` (the LLVM apt/vcpkg steps),
  `research_plan.md`, `future_ai_mission_scope.md`.
- `prerequisites.md` — tool/language matrix (this repo's prereq list).
- `specifications/`, `requirements/`, `reviews/`, `research/` — reference material.

## 5. Build & defines (what flips what)

| Define | Set when | Effect |
|---|---|---|
| `DEV_SIL_FRONTEND_REAL` | Slang found | `slang_adapter.cc` in `frontend` lib |
| `DEV_SIL_FRONTEND_STUB` | Slang missing | `stub_frontend.cc` |
| `DEV_SIL_BACKEND_REAL` | LLVM found | `compiler/llvm_emitter.cc` in `backend` lib |
| `DEV_SIL_BACKEND_STUB` | LLVM missing | `stub_backend.cc` |

CMake flips these automatically from `find_package()` results; reconfigure after
installing a dependency. OpenSSL presence toggles real-vs-stub SHA-256 in `cache.h`.

## 6. Standing constraints (don't trip these)

1. Never link Verilator into DevSil (external process only).
2. Missing dependency → report + propose, don't auto-install.
3. No success claim without evidence (ctest output).
4. Append every action to `logs/execution_trace.log`.
5. Preserve the IR contract in `src/core/ir.h`.
6. C++20, RAII mandatory, 4-space indent, Allman braces, 100 cols.

## 7. Quick routing ("I want to X")

- Add a new specimen → `tests/specimens/<name>.sv`, add parity case in `native_verilator_parity_test`.
- Change IR → `core/ir.h` + `unit/ir_test.cpp` (contract! notify eda-chief-architect).
- Change scheduler → `core/engine/engine.cc` (IEEE 1800 regions; see memory `ieee-1800-sv-scheduling-semantics`).
- T-009 emitter → `compiler/llvm_emitter.{h,cc}` + `unit/llvm_emitter_test.cpp`.
- T-008 cache → `compiler/{cache.h,dependency_analyzer.h,sha256_utils.h}` + `cmake/devsil_cache.cmake`.
- Build config → `src/CMakeLists.txt`, root `CMakeLists.txt`, `cmake/`.
- Where am I in the project → `management/TASK_BOARD.md` + current `missions/MISSION_T-*.md`.
