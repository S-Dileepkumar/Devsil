# Changelog

All notable changes to **DevSil** are documented in this file.

## [0.1.0] - 2026-12-21

### Added
- **Frontend & Elaboration:** Real Slang SystemVerilog/Verilog-1364 adapter (`src/frontend/slang_adapter.cc`), `GenerateBlock`/`GenerateBlockArray` traversal, multi-file CLI, `-f`/`-F` EDA filelists, `+incdir+`/`-I`, `+define+`/`-D`, and built-in Apache-2.0 UVM core package (`--with-uvm`, `third_party/uvm/`).
- **Simulation Engines:**
  - Native delta-cycle engine (`--sim native`) with IEEE 1800-2017 scheduling regions, auto-clock, `--4state` X/Z propagation, `Active`-region DPI-C queue, and `Observed`-region SVA (`assert`/`cover` -> `DSV-5001`).
  - External-process Verilator parity engine (`--sim verilator`, GPLv2 boundary preserved).
  - LLVM compiled-kernel runtime (`--sim compiled`, `src/runtime/compiled_kernel.*`) for native `.o` -> `.so` -> `dlopen` execution.
- **Waveforms & Coverage:** Valid IEEE 1364 VCD writer, GTKWave-compatible FST writer (`--format fst`, `vcd2fst`/`fst2vcd` verified), SQLite coverage DB (`--coverage`, `--max-memory`), and multi-seed coverage merge (`--merge-coverage`).
- **Developer Tools:** Unified diagnostics funnel (`--Werror-`, `--Wno-`, `--diag-format gcc|json|msvc`), interactive `--debug-cli`, state save/restore, SV linter (`--lint`, `--lint-json`, `--preview`, `--apply`, `--undo`), `--uvm-extract`, and external Ollama AI engine (`AI-016`, `execvp` boundary).
- **Phase B–D Foundations:** `SvClassRegistry`, `SvVirtualInterface`, dynamic containers, `SvConstraintSolver`, `UvmPhaseRunner`/`UvmConfigDb`, `StaticPartitioner`, `MergedCoverageDb`, and `AiPlatformRouter`.
- **CI & Packaging:** Automated GitHub Actions build/test matrix (`ci.yml`) and gated tag-based release workflow (`release.yml`).

### Verification
- `29/29` CTest suites passing locally (real Slang + LLVM + Verilator build).
- `chipsalliance/sv-tests`: `609/644` (`94.6%`) expected-pass with `--with-uvm` (`uvm_resource_db` added after sweep), `68/72` (`94.4%`) expected-fail rejected.
- `antmicro/verilator-verification`: `77/147` (`52.4%`) positive tests passing (`100%` on `asserts`, `class`, `class-params`, `rand-types`, `randomize`, `virtual-interfaces`).
