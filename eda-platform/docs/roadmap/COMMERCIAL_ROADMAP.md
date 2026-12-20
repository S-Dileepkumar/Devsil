# DevSil — Commercial-Grade EDA Roadmap (65% → 100%)

**Current Baseline (2026-12-21):** `T-001`–`T-023` + `T-P0` + `T-FST` + `AI-016` `COMPLETED` (`25/25` CTest suites passing, `AXI/` & `opentitan.f` elaborating with `0` errors, IEEE 1364 VCD + `fst2vcd`-verified FST).

This roadmap defines every remaining milestone required to take DevSil from an Apache-2.0 RTL-to-simulation workbench (~65% commercial readiness) to a **commercial-grade SystemVerilog/UVM simulator & verification platform** competitive with industry tools.

---

## 1. Benchmark Guidance from Leading EDA Tools

| Tool / Ecosystem | What Works Best in Industry | How DevSil Adopts the Concept (Clean-Room, Apache-2.0) |
|---|---|---|
| **Synopsys VCS / Cadence Xcelium** | Compiled-kernel simulation speed, full IEEE 1800-2017 OOP/UVM/SVA/constrained-random, multi-seed regression & coverage merge | Wire LLVM machine codegen (`llvm_machine_emitter`) as primary execution engine; add SV class/UVM/SVA runtime + UCIS coverage merge |
| **Siemens Questa / Visualizer** | Unified source + waveform + schematic + assertion debug, deterministic transaction/wave correlation | Upgrade `src/gui/waveform_viewer.html` with FST parsing, source-line click-through, and transaction/UVM hierarchy views |
| **Verilator** | Static graph partitioning (`--threads`), 2-state speed with opt-in 4-state, strict `-Werror-<code>` lint discipline | Keep external-process parity testing; adopt static/multicore partitioning in LLVM-compiled simulation kernels |
| **Verible (Google)** | Production-grade SV style/lint rules, formatting, and AST-based indexing | Upgrade `sv_linter` from line/regex rules to Slang AST rules (15+ IEEE/synthesis/CDC lint rules + safe auto-fix) |
| **Surfer** | Ultra-fast modern FST/VCD waveform viewer with WASM/GPU rendering and protocol decoders | Adopt fast binary FST indexing and protocol-aware (AXI/TileLink) signal grouping in the GUI |
| **CIRCT / LLVM** | SSA/MLIR-to-LLVM native lowering for hardware simulation | Lower `ir::CompileUnit` directly into compiled LLVM tick/eval kernels + JIT/AOT caching (`T-008` + `T-009`) |
| **FuseSoC / OpenTitan DV** | `.f` filelists, multi-package SoCs, automated nightly regressions & coverage dashboards | Already seeded (`T-020`: `-f`, `+incdir+`, `+define+`, `opentitan.f`); expand to full OpenTitan IP/SoC simulation |

> **Legal & IP Guardrail:** Per `eda-platform/docs/features_without_legal_issuses`, all implementations follow public IEEE standards (1800, 1364, 1800.2, UCIS) and Apache-2.0 components only — zero proprietary formats (WLF/UCDB) or GPLv2 linkage.

---

## 2. Phased Roadmap to Commercial Release

### Phase A — Compiled Simulation & Full SV Runtime (65% → 80%)
| Task ID | Milestone | Scope & Exit Criteria |
|---|---|---|
| **T-024** | **LLVM Compiled-Kernel Runtime** | Bridge `llvm_machine_emitter` (`T-009`) directly into `NativeSimEngine` so RTL executes as compiled native machine code (`O2`/`O3`) with `NativeVerilatorParity_TESTS` green and ≥10× speedup over interpreted IR on 10K+ gate designs. |
| **T-025** | **4-State X/Z & Full SV Operators** | Complete 4-state (`0/1/X/Z`) bitwise/arithmetic/casez/casex propagation (`--4state`), signed/unsigned width rules, and `always_latch` / `for` / `while` / `case` / `function` / `task` execution in both interpreted and LLVM-compiled paths. |
| **T-026** | **Live DPI-C & SVA Runtime** | Dispatch `ActiveRegionDpiQueue` (`dpi_runtime`) inside `NativeSimEngine`'s IEEE 1800-2017 §6.6 region loop (with `svLogicVecVal`/`svBitVecVal` + `svScope`), and evaluate `assert property` / `cover property` in the `Observed` region (`DSV-5001`, coverage DB hits). |

### Phase B — Full UVM, Constrained Random & OpenTitan Execution (80% → 92%)
| Task ID | Milestone | Scope & Exit Criteria |
|---|---|---|
| **T-027** | **SV OOP, Virtual Interfaces & Dynamic Types** | Execute SV `class` allocation/inheritance/virtual methods, `virtual interface` handles, dynamic arrays (`WDATA[]`), queues, and `mailbox`/`semaphore` in `NativeSimEngine`. |
| **T-028** | **Constrained-Random Solver (`randomize()`)** | Extend `RandomSolver` (`T-012`) to solve inline `constraint` blocks (`inside`, `->`, `solve ... before`, array `.size()`) at runtime; pass `AXI/AXI_TB/axi_trans.sv` constraints. |
| **T-029** | **Full UVM & OpenTitan DV Execution** | Run `AXI/AXI_TOP/top.sv` (`--with-uvm`) and OpenTitan IP testbenches (`prim_pkg`, `tlul_if`, `opentitan_top`) end-to-end with `run_test()`, `uvm_config_db`, sequence/driver/monitor/scoreboard phases, and valid `.fst` waveforms. |

### Phase C — Scale, Coverage Merge, GUI & Regression Platform (92% → 98%)
| Task ID | Milestone | Scope & Exit Criteria |
|---|---|---|
| **T-030** | **Multicore Partitioned Sim & 100K+ Scale** | Static graph partitioning (`--threads N`), parameter-aware incremental caching (`instance_params` DAG), and parallel Slang elaboration (<45s compile, <1 GB RSS on 100K-line designs). |
| **T-031** | **UCIS Coverage Merge & Slang-AST Linter** | Multi-seed SQLite/UCIS coverage merge (`devsil merge`), HTML/JSON coverage reports, and 15+ Slang-AST lint rules in `sv_linter` (CDC/latch/width/unused/blocking-in-ff). |
| **T-032** | **Interactive FST Waveform & Debug GUI** | Upgrade `src/gui/waveform_viewer.html` to load binary `.fst` + `.vcd`, add AXI/TileLink protocol transaction grouping, source-code cross-probing, and `--debug-cli` live variable inspection. |

### Phase D — Commercial Packaging & Optional AI Intelligence (98% → 100%)
| Task ID | Milestone | Scope & Exit Criteria |
|---|---|---|
| **T-033** | **Release Packaging, Docs & Full CI** | Cross-distro Linux/WSL2/macOS release binaries, manpages, FuseSoC/CMake/Cocotb adapters, and full Slang + LLVM + Verilator matrix in GitHub Actions. |
| **AI-017..025** | **AI Verification Copilot (Post-Sim-Parity)** | Activate `AI-017`–`AI-025` (`future_ai_mission_scope.md`) *after* Phase B: simulation-validated RTL/TB generation, RAG over failing waveforms/diagnostics, and local LoRA fine-tuning. |

---

## 3. Immediate Next Step
Start **Phase A (`T-024`: LLVM Compiled-Kernel Runtime)** so DevSil gains native compiled-simulation speed while keeping `NativeVerilatorParity_TESTS` 100% green.
