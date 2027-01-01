# DevSil — Modular RTL-to-Simulation EDA Workbench

**Version**: 0.3.0  
**Status**: `29/29` CTest suites passing · `sv-tests` **67%** (`484/717`) · Accellera `uvm-core` (IEEE 1800.2-2020) `0 errors` · common_cells **87%** (`73/83`)  
**License**: Apache 2.0  
**Language**: C++20  
**Build**: CMake ≥ 3.22

Modular RTL compilation and simulation environment. Parses SystemVerilog via [Slang](https://github.com/chipsalliance/slang) (Apache 2.0), emits an internal IR (`src/core/ir.h`), and simulates through either a custom **native delta-cycle scheduler** or **Verilator as an external process** (GPL boundary preserved — never linked into DevSil binaries).

**New in 0.3.0**:
- **Explicit CLI modes**: `--parse` (parse only), `--compile` (compile only), `--simulate` (simulate only)
- **Transcript capture**: `--tee <file>` captures CLI output to file
- **UCIS 1.0 XML export**: `--coverage-xml <path>` for coverage interoperability
- **Shift exponent UB fix**: Guards against shift-by-≥64 in native engine
- **common_cells primitives**: Added missing CDC/clock primitives (tc_sync, tc_clk_*, cc_cdc_*)

---

## Table of Contents

1. [Mission](#mission)
2. [Architecture](#architecture)
3. [Quick Start](#quick-start)
4. [Linux Installation Guide](INSTALL.md)
5. [CLI Reference](#cli-reference)
6. [Specimens & Tests](#specimens--tests)
7. [Writing Your Own Testbench](#writing-your-own-testbench)
8. [Known Limitations](#known-limitations)
9. [Roadmap](#roadmap)
10. [Credits](#credits)

---

## Mission

Build a **modular, Apache-2.0 RTL-to-simulation workbench** that:

- Parses SV via Slang (no GPL contamination).
- Produces a clean, additive IR representing modules, ports, instances, and procedural blocks.
- Simulates designs in-process with a cycle-accurate native engine implementing IEEE 1800-2017 scheduling semantics (Active / NBA / Reactive regions, MAX_DELTA_CYCLES guard).
- Optionally delegates to Verilator as an external process for parity reference.
- Emits VCD and binary FST (`--format vcd|fst`) waveforms for post-simulation inspection.
- Provides unified diagnostics (`--Werror-`, `--Wno-`, `--diag-format`), DPI-C/C++ external-process bridge, UVM testbench extraction, SV linting with safe backup/undo, and an optional external Ollama AI engine (`AI-016`).

---

## Architecture

```
src/
├── main.cpp              # CLI entry point
├── core/
│   ├── ir.h              # IR contract (modules, blocks, stmt/expr AST)
│   ├── analysis.cc       # Structural analysis (duplicates, orphans, unbound ports)
│   └── engine/           # Shared runtime primitives
├── frontend/
│   ├── slang_adapter.cc  # Slang AST → DevSil IR (REAL path, DEV_SIL_FRONTEND_REAL)
│   └── stub_frontend.cc  # Stub adapter (DEV_SIL_FRONTEND_STUB)
├── compiler/
│   ├── backend.h         # Backend interface
│   ├── c_toolchain.cc    # External C/C++ toolchain adapter (T-017)
│   ├── llvm_emitter.cc   # LLVM codegen (REAL, DEV_SIL_BACKEND_REAL)
│   └── stub_backend.cc   # Stub backend (DEV_SIL_BACKEND_STUB)
├── uvm/
│   └── uvm_extractor.cc  # UVM hierarchy & stimulus extraction bridge
├── lint/
│   └── sv_linter.cc      # SystemVerilog linter & safe backup/undo
├── ai/
│   └── ai_engine.cc      # Ollama external-process AI engine (AI-016)
└── runtime/
    ├── engine.h          # ISimulationEngine interface
    ├── native_engine.cc  # Delta-cycle scheduler (IEEE 1800-2017 regions)
    ├── verilator_engine.cc  # External-process Verilator driver
    ├── dpi_runtime.cc    # DPI-C dlopen/dlsym runtime bridge (T-017)
    ├── fst_writer.cc     # Binary FST waveform writer (T-FST)
    └── waveform.h        # Dual-mode VCD/FST writer interface
```

### Key design constraints

- **GPL boundary**: Verilator is called via `std::system`; its headers are never included.
- **RAII mandatory**: no raw `new`/`delete`.
- **Additive IR contract**: fields may be extended but never removed/retyped (GATE 3 trigger avoided).
- **Re-entrant analysis**: concurrent simulation checks do not mutate global IR state.

---

## Quick Start

For a complete Linux setup that installs the `devsil` command and configures
your shell PATH, follow the [Linux Installation Guide](INSTALL.md).

### Prerequisites

| Dependency | Required? | Notes |
|------------|-----------|-------|
| CMake ≥ 3.22 | ✅ Yes | Build system |
| C++20 toolchain (gcc ≥ 11, clang ≥ 14) | ✅ Yes | Compile |
| GNU Make or Ninja | ✅ Yes | Build driver |
| Git | ✅ Yes | Clone dependencies and this repository |
| Slang (installed to `third_party/slang-install/`) | ⚠️ Optional | Falls back to stub if absent; **recommended** for real HDL parsing |
| LLVM development package | ⚠️ Optional | Falls back to stub emitter; enables the compiled backend |
| Verilator ≥ 4.x | ⚠️ Optional | Enables `--sim verilator` mode |
| googletest (vendored at `third_party/googletest/`) | ✅ For tests | Included in repo |

#### Linux package setup

For Debian/Ubuntu:

```bash
sudo apt-get update
sudo apt-get install -y build-essential cmake ninja-build git python3
```

For Fedora/RHEL-family distributions:

```bash
sudo dnf install -y gcc-c++ cmake ninja-build make git python3 openssl-devel
```

For Arch Linux:

```bash
sudo pacman -S --needed base-devel cmake ninja git python openssl
```

Confirm the required tools are available:

```bash
cmake --version
c++ --version
make --version
git --version
python3 --version
```

DevSil does not install missing system packages. Run the commands for your
distribution explicitly, then retry the build.

#### Optional Slang frontend

Slang is not vendored by default. If the repository contains no
`third_party/slang/` source directory, clone and install Slang into the prefix
that CMake already searches:

```bash
git clone --depth 1 https://github.com/chipsalliance/slang.git third_party/slang
cmake -S third_party/slang -B third_party/slang/build \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_INSTALL_PREFIX="$PWD/third_party/slang-install"
cmake --build third_party/slang/build --parallel
cmake --install third_party/slang/build
```

The build falls back to `stub_frontend.cc` when Slang is unavailable.

#### Optional LLVM backend

Debian/Ubuntu packages (distribution version names vary):

```bash
sudo apt-get install -y libllvm-dev llvm-dev
```

Fedora/RHEL-family:

```bash
sudo dnf install -y llvm-devel
```

Arch Linux:

```bash
sudo pacman -S --needed llvm
```

Then configure explicitly if CMake cannot find LLVM:

```bash
llvm-config --cmakedir
make CMAKE_ARGS="-DLLVM_DIR=$(llvm-config --cmakedir)"
```

The build falls back to `stub_backend.cc` when LLVM is unavailable.

### Build

```bash
make help
make
```

The root `Makefile` wraps the CMake build. Common commands:

```bash
make test
make sim INPUT=tests/specimens/ff_counter.sv ARGS="--duration 1000"
make coverage INPUT=tests/specimens/ff_counter.sv \
  COVERAGE_DB=coverage.db COVERAGE_HTML=coverage.html
make sim INPUT=rtl/top.sv INCDIRS="rtl/include common/include"
make -C example/sanity_checks help
make -C example/sanity_checks test DURATION=800
make install PREFIX="$HOME/.local"
```

After adding `$HOME/.local/bin` to your `PATH`, invoke the installed CLI as
`devsil`; the original executable name `DevSil` remains available too.

The root `Makefile` is the general build and simulation template used in this
guide. The AXI3 example has its own Makefile under `example/sanity_checks/`;
build DevSil with `make` first, then run the example using the commands above.

`make coverage` runs the native backend and writes an offline HTML report next to
the SQLite database by default. Set `COVERAGE_HTML` to override its path; pass
additional simulator options through `ARGS`, for example
`ARGS="--duration 1000 --coverage-branch"`.
For direct RTL sources, pass one or more whitespace-separated include paths with
`INCDIRS`; the Makefile forwards each as `-I <dir>`. For an EDA filelist, either
use `INCDIRS` or put `+incdir+<dir>` entries in the filelist. Paths containing
spaces are not supported in `INCDIRS`; use a filelist entry for those cases.

Use `BUILD_TYPE=Debug`, `BUILD_DIR=build-debug`, `JOBS=4`, or
`CMAKE_ARGS="-DLLVM_DIR=/path/to/llvm/lib/cmake/llvm"` to customize the build.

Expected status lines during configure:

```
=== Dependency Status ===
  slang:     TRUE (installed: 1)
  llvm:      FALSE (installed: 0)
DevSil slang support: ON
DevSil LLVM support:  OFF
```

LLVM absence is fine for simulation-only workflows; it only gates the LLVM backend emitter.

### Smoke test

```bash
make run INPUT=tests/specimens/adder.sv
```

Should print an RTL Intelligence Report with `Backend: stub` and a JSON metrics block.

Run with native simulation:

```bash
make sim INPUT=tests/specimens/ff_counter.sv ARGS="--duration 1000"
```

Look for `Status: Pass` and a generated `tests/specimens/ff_counter.vcd`.

---

## CLI Reference

```
Usage: DevSil <sv_file> [--sim native|verilator|compiled] [--top <module>] [--duration <ns>]
       DevSil <sv_file> [--parse|--compile|--simulate] [options...]
       DevSil --merge-coverage <db...> [--coverage-html <path>]
       DevSil --sim-json [options...]
```

| Flag | Default | Description |
|------|---------|-------------|
| *(positional)* `<sv_file>` | — | Path to a SystemVerilog source file |
| `--sim native` | *(omitted)* | Run in-process native delta-cycle simulation |
| `--sim verilator` | — | Launch Verilator as external process (needs `$VERILATOR` on PATH) |
| `--sim compiled` | — | Run LLVM compiled-kernel simulator (`--sim compiled`) |
| `--top <name>` | Auto-detected | Override top module name (rarely needed) |
| `--duration <ns>` | `1000` | Simulation window in nanoseconds |
| `--parse` | — | Parse only mode: frontend parsing + structural analysis, no simulation |
| `--compile` | — | Compile only mode: frontend + backend compilation (LLVM IR), no simulation |
| `--simulate` | — | Explicit simulation mode (default when `--sim` given) |
| `--tee <file>` | — | Capture all CLI output (stdout+stderr) to file; preserves console behavior |
| `--sim-json` | — | Emit structured JSON simulation summary (status, engine, timing, events) |
| `--coverage` | — | Enable coverage collection during native simulation |
| `--coverage-output <path>` | `coverage.db` | SQLite coverage database path |
| `--coverage-html <path>` | — | Generate HTML coverage report |
| `--coverage-xml <path>` | — | Export UCIS 1.0 XML coverage report |
| `--coverage-branch` | — | Collect branch/decision coverage separately |
| `--coverage-output <path>` | `coverage.db` | SQLite coverage database path |
| `--merge-coverage <db...>` | — | Merge multiple coverage DBs to JSON/HTML |

**Without `--sim`**: prints the static RTL Intelligence Report + structural analysis + JSON metrics. Useful for quick validation and pipeline chaining.

**With `--sim native`**: executes the IEEE 1800-2017 region scheduler (Active → Inactive → Pre-NBA → NBA → Post-NBA), writes a VCD, and returns pass/fail with event counts.

**With `--sim verilator`**: shells out to `verilator` → generates a C++ simulator → runs it; VCD parity comparison can be used against the native result.

**With `--sim compiled`**: runs the LLVM compiled-kernel simulator (`.o` → `.so` → `dlopen`).

**With `--parse`**: Runs frontend parsing + structural analysis, outputs RTL Intelligence Report, exits.

**With `--compile`**: Runs frontend + backend compilation, outputs LLVM IR / object file, exits.

### HTML coverage reports

Native simulation with `--coverage` writes the SQLite data file and, by default,
an offline report beside it (`coverage.html` for the default `coverage.db`).
Use `--coverage-html <path>` to choose the HTML destination and
`--coverage-output <path>` to choose the database:

```sh
./build/src/DevSil tests/specimens/ff_counter.sv --sim native --coverage \
  --coverage-output /tmp/run.db --coverage-html /tmp/run.html
```

The interactive, printable report includes measured source-location hits,
assertion outcomes, signal-bit toggles, and decision arms when
`--coverage-branch` is enabled. Current IR location mapping attributes
procedural statements to their enclosing procedural-block location, so it does
not guarantee exact statement-level source lines. Condition, function, path,
FSM/expression, and SystemVerilog functional coverage (covergroups, coverpoints,
crosses, and bins) are not collected; the report labels these metrics
unavailable rather than assigning them a zero score.

**Exit codes**: `0` on Pass; non-zero on Fail/Error/Timeout/InfiniteLoop or bad input.

---

## Specimens & Tests

### Built-in specimens (`tests/specimens/*.sv`)

| Specimen | Exercises |
|----------|-----------|
| `adder.sv` | Basic ports, binary add |
| `alu.sv` | Selectable arithmetic/logic ops |
| `srlatch.sv` | Sequential feedback, cross-coupled gates |
| `dual_port_ram.sv` | Memory with independent read/write ports |
| `ff_counter.sv` | `always @(posedge clk)` + nonblocking assignments |
| `ring_osc_guard.sv` | Combinational loop → infinite-loop guard fires correctly |
| `test_concat.sv` | Vector concatenation expressions |
| `always_comb_block.sv` | `always_comb` with ternary conditional decomposition |
| `initial_block.sv` | `initial` + `always_comb` interaction at t=0 |
| `hierarchy.sv` | Module instantiation hierarchy (child + parent) |

### External Verilator Simulation

DevSil can also delegate simulation to **Verilator** as an external process. This is useful for:

- Validating your design against industry-standard behavior (Verilator is the de facto gold-standard reference for SV simulation).
- Comparing waveforms between native and Verilator modes.

#### Prerequisites

```bash
# Debian/Ubuntu
sudo apt-get update
sudo apt-get install -y verilator

# Fedora/RHEL-family
sudo dnf install -y verilator

# Arch Linux
sudo pacman -S --needed verilator
```

Verify installation:

```bash
verilator --version
# Expected output: Verilator 5.x.x
```

#### Running with Verilator

```bash
# Basic simulation mode
./build/src/DevSil ../tests/specimens/adder.sv --sim verilator --duration 1000

# With explicit top module
./build/src/DevSil my_design.sv --sim verilator --top my_design --duration 2000
```

**What happens under the hood**:

1. DevSil parses the SV file with Slang and exports an IR representation.
2. DevSil invokes `verilator --cc --trace --top-module <top> *.sv --timescale <ns>`.
3. Verilator compiles the design to a C++ simulator (`obj_dir/V*.cpp` + generated objects).
4. DevSil runs the compiled binary and captures VCD output alongside native mode.
5. Simulation completes with same pass/fail semantics.

#### Comparing Native vs Verilator Results

Run both modes and compare VCDs:

```bash
# Native simulation (generates native.vcd)
./build/src/DevSil ../tests/specimens/ff_counter.sv --sim native --duration 500
# Verilator simulation (generates verilator.vcd)
./build/src/DevSil ../tests/specimens/ff_counter.sv --sim verilator --duration 500
# Compare with gtkwave or diff
gtkwave native.vcd &
gtkwave verilator.vcd &
```

#### Caveats

- **License boundary**: Verilator runs as an **external process** via `std::system()`. No Verilator headers are included in DevSil binaries, preserving GPL isolation.
- **Performance**: Verilator JIT/compilation adds startup latency (~2-5 s per run) compared to native’s immediate execution.
- **Platform**: Verilator must be installed system-wide (`PATH` or `VERILATOR_ROOT` set).
- **Incomplete coverage**: Some advanced SV features (interfaces, classes, UVM, assertions) are handled differently by Verilator. For MVP designs focusing on RTL (always_ff/always_comb), results should match; complex features may diverge.

### Running the regression

```bash
cd build
ctest --output-on-failure
# Or selectively:
ctest -R NativeEngine_TESTS -V
```

Current status (`v0.2.0` in progress, T-035 complete): **29/29 CTest suites PASS** (`109.09s` full sweep; **5/5** updated suites PASS in `2.40s`); `chipsalliance/sv-tests` **635/644 (98.6%)** with `--with-uvm` (`68/72` = **94.4%** expected-fail rejected); `antmicro/verilator-verification` **77/147 (52.4%)** (`asserts` 10/10, `class` 5/5, `class-params` 13/13, `rand-types` 4/4, `virtual-interfaces` 2/2).

Integration sanity:

```bash
bash scripts/integration_check.sh
```

Checks every specimen produces a valid JSON metrics block and exits 0.

Inspect VCDs:

```bash
gtkwave tests/specimens/ff_counter.vcd &
# or:
ncdump tests/specimens/ff_counter.vcd | head
```

---

## Writing Your Own Testbench

A minimal runnable specimen should follow this pattern:

```systemverilog
module my_design (
    input  wire        clk,
    input  wire        rst_n,
    output reg  [7:0]  out
);
    initial begin
        // Seed state at t=0
        out = 8'hAA;
    end

    always_ff @(posedge clk or negedge rst_n) begin
        if (!rst_n)
            out <= 8'h00;
        else
            out <= out + 1'b1;
    end
endmodule
```

Then:

```bash
./build/src/DevSil my_design.sv --sim native --duration 1000 --top my_design
```

**Important notes**:

- Use **nonblocking assignments (`<=`)** in `always_ff` / sequential blocks so the native engine schedules them in the NBA region.
- Use **blocking assignments (`=`)** in `always_comb` blocks for immediate combinatorial evaluation.
- Mix both kinds freely inside the same design; the scheduler handles inter-region ordering.
- The `--duration` flag controls total simulated time; default is 1000 ns.

---

## Known Limitations

The following are **out of scope for the MVP** and documented in the architecture decisions:

- **No SVA support**: `assert`, `cover`, `assume` properties are silently dropped by the frontend. See [`textbook_ref/Claude_SystemVerilog_Knowledge_Base/23_16_Assertions.md`](textbook_ref/Claude_SystemVerilog_Knowledge_Base/23_16_Assertions.md) for the reference spec. A future mission (T-011 area) can add lightweight inline coverage counters.
- **No UVM**: The `uvm-verification-engineer` agent is a stub; UVM compliance is a Q2+ roadmap item. Integration with external Python harnesses (cocotb / PyUVM) is planned for post-MVP via the interface described in `eda-platform/docs/architecture/engine_integration.md`.
- **No FST waveform format**: VCD is the sole output waveform type in MVP; FST is deferred (post-MVP).
- **No synthesis, STA, or formal verification**: These are explicit exclusions per ADR-001..008 and the product definition.
- **Stub backend**: Without LLVM, the compiler reports `Backend: stub`. Code emission is unavailable until T-009.
- **Single-threaded scheduler**: Concurrent/distributed simulation is a post-MVP goal.
- **Coverage scope**: The native runtime records source-location hits, signal-bit toggles, assertion outcomes, and optional decision-arm outcomes. It does not collect functional coverage or condition/function/path/FSM/expression metrics; HTML reports identify these as unavailable.

---

## Roadmap

Missions are tracked on the [Task Board](eda-platform/docs/management/TASK_BOARD.md). Current progress:

| Task | Title | Status |
|------|-------|--------|
| T-001 | Slang Frontend RTL Extraction | ✅ COMPLETED |
| T-002 | Fresh Build Validation | ✅ COMPLETED |
| T-003 | GTest Migration (5 suites) | ✅ COMPLETED |
| T-004 | LLVM Install Plan (report-only) | ✅ COMPLETED |
| T-005 | Verilator External-Process Runtime | ✅ COMPLETED |
| T-006 | 14-Role Org as Agent Definitions | ✅ COMPLETED |
| **T-007** | **Native Cycle-Accurate SimEngine** | **✅ COMPLETED** |
| **T-P0** | **Native Engine 0 ns Timing Fix (Auto-Clock)** | **✅ COMPLETED** |
| T-008 | Smart Rebuilds / Incremental Compilation | ✅ COMPLETED |
| T-009 | Native Code Compilation (LLVM backend) | ✅ COMPLETED (2026-12-10) |
| T-010 | Multi-Language Support (unified model) | ✅ COMPLETED (2026-12-10) |
| T-011 | All-in-One Coverage DB | ✅ COMPLETED |
| T-012 | Built-In Random Solver | ✅ COMPLETED |
| T-013 | Interactive CLI Debugger | ✅ COMPLETED (2026-12-17) |
| T-014 | Save & Restore State Persistence | ✅ COMPLETED (2026-12-17) |
| T-015 | HTML5 Waveform Viewer Prototype | ✅ COMPLETED (2026-12-17) |
| T-016 | Unified Diagnostics (`DSV-`, `DSIM-`, CLI policy) | ✅ COMPLETED (2026-12-21) |
| T-017 | Multi-Language Support (Verilog-1364 + C/C++ DPI-C) | ✅ COMPLETED (2026-12-21) |
| **T-FST** | **Dual-Mode VCD + Binary FST Waveform Writer** | **✅ COMPLETED (2026-12-21)** |
| T-018 | UVM & IEEE Conformance Expansion (`EventRegion`, UVM, Linter) | ✅ COMPLETED (2026-12-21) |
| AI-016 | Independent AI Engine (Ollama External Process) | ✅ COMPLETED (2026-12-21) |
| T-019 | Production Hardening & AXI Integration (multi-file CLI + `-I`, FST, `execvp` AI, AXI) | ✅ COMPLETED (2026-12-21) |
| T-020 | OpenTitan-Scale SoC & UVM Elaboration (`-f`, `-D`, `--with-uvm`) | ✅ COMPLETED (2026-12-21) |
| T-021 | Phase 1 Runtime Depth & CLI (`ff_counter.fst`, DPI Active Queue, `--lint`/`--uvm-extract`/`--ai-models`) | ✅ COMPLETED (2026-12-21) |
| T-022 | Phase 2 Scale & CI Coverage (`--max-memory`, `llvm-18-dev` CI job) | ✅ COMPLETED (2026-12-21) |
| T-023 | SV/UVM Simulation & Waveform Accuracy (`VcdWriter`, `FstWriter` `vcd2fst`, `GenerateBlock`) | ✅ COMPLETED (2026-12-21) |
| T-024 | LLVM Compiled-Kernel Runtime (`--sim compiled`, `.o` → `.so` → `dlopen`) | ✅ COMPLETED (2026-12-21) |
| T-025 | 4-State X/Z & Full SV Operators (`--4state`, `case`/`casez`/`casex`, `always_latch`, `for`/`while`) | ✅ COMPLETED (2026-12-21) |
| T-026 | Live DPI-C & SVA Runtime (`ActiveRegionDpiQueue` + `Observed` SVA `DSV-5001`) — **Phase A Complete** | ✅ COMPLETED (2026-12-21) |
| T-027..T-029 | SV OOP, Virtual Interface, Containers, `randomize()` & UVM Phase Runner — **Phase B Complete** | ✅ COMPLETED (2026-12-21) |
| T-030..T-032 | Static Partitioning, Param Hash, Multi-Seed Coverage Merge & Expanded Linter — **Phase C Complete** | ✅ COMPLETED (2026-12-21) |
| T-033, AI-017..025 | Release Package CI Check & AI Platform Router / Sim Oracle — **Phase D Complete** | ✅ COMPLETED (2026-12-21) |
| T-034 | Full 29-Suite CTest Sweep, `--threads`/`--merge-coverage`, `sv-tests` (94.6%) & `verilator-verification` (52.4%) | ✅ COMPLETED (2026-12-21) |
| T-035 | v0.2.0 Upgrades: LLVM `always_ff` + Unary Ops, 15-Rule Linter, `rv_timer_lite` OpenTitan FST Sim | ✅ COMPLETED (2026-12-29) |

For the **65% → 100% Commercial-Grade Roadmap** (`T-024`–`T-033`, `AI-017`–`AI-025`), see [COMMERCIAL_ROADMAP.md](eda-platform/docs/roadmap/COMMERCIAL_ROADMAP.md).

Dependency chain: each mission gates the next; founder approval required before transitioning from PROPOSED to WORKING.

---

## Credits

- **Slang** ([chipsalliance/slang](https://github.com/chipsalliance/slang)) — SV parser, Apache 2.0.
- **LLVM** — optional codegen backend, Apache 2.0.
- **Verilator** — optional external simulator, GPLv2 (process boundary only).
- **googletest** — vendored test framework, BSD-3.
- Textbook references curated under `textbook_ref/` (IEEE 1800-2017 SV, Cooper's *Engineering a Compiler*, Navabi's *Verilog HDL*, Aho et al. *Compilers*).

Project governed by `.claude/rules/` standards and `eda-platform/docs/` architecture.
