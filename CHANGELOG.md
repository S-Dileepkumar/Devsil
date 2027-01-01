# Changelog

All notable changes to **DevSil** are documented in this file.

## [0.3.0] - 2027-01-01

### Added
- **Explicit CLI Modes (`T-054`):** `--parse` (parse only), `--compile` (compile only), `--simulate` (explicit simulation mode) for clear stage boundaries.
- **Transcript Capture (`T-055`):** `--tee <file>` captures all CLI output (stdout+stderr) to file while preserving console behavior and exit status; reports write failures explicitly.
- **UCIS 1.0 XML Coverage Export (`T-053`):** `--coverage-xml <path>` exports clean-room UCIS 1.0 XML from measured SQLite coverage (FileSet, LineCoverage, AssertionCoverage, ToggleCoverage).
- **Shift Exponent UB Fix:** Guarded shift-by-width in `native_engine.cc` force command (`width==0` → mask=0) to avoid UB on shift-by-≥64.
- **Common_Cells Primitive Modules:** Added missing CDC/clock primitives to `external_benchmarks/common_cells/include/common_cells/primitives.sv`:
  - `tc_sync` (multi-stage synchronizer with `clk_i`/`rst_ni`/`serial_i`/`serial_o`)
  - `tc_clk_xor2`, `tc_clk_mux2`, `tc_clk_gating`, `tc_clk_or2`, `tc_clk_xor2`
  - `cc_cdc_reset_ctrlr_half`, `cc_cdc_4phase_src`, `cc_cdc_4phase_dst`, `cc_cdc_reset_ctrlr`
  - Enables 87% (73/83) common_cells modules to pass

### Fixed
- **Shift Exponent UB:** Guarded `(1ULL << width)` when `width==0` or `width>=64` in `native_engine.cc` force command (`src/runtime/native_engine.cc:398/406`).
- **VCD/GTKWave Compatibility:** Added `$timescale`/`$enddefinitions`/`$dumpvars` validation test (`VcdGtkwCompatibility`).
- **T-054/T-055 CLI Features:** Explicit modes and transcript capture fully implemented.

### Verification
- **Full CTest regression:** `29/29` suites PASSED (`107s`, real Slang v12.2 + LLVM 18 + Verilator 5.020).
- **`common_cells`**: `87%` (`73/83`) modules pass (missing submodules in library itself).
- **`sv-tests`**: `67%` (`484/717`) pass; remaining gaps are unsupported SV constructs (real types, enums, specparams, classes).
- **All 29 DevSil CTest suites PASS** (`107s`).

## [0.2.0] - 2026-12-29

### Added
- **Universal CLI & Nightly Compliance (`T-042`, `T-043`):**
  - Added `--single-unit`, `-y <dir>`, `-v <file>`, `+libext+<ext>` forwarding to Slang (`src/frontend/slang_adapter.cc`, `src/main.cpp`).
  - Upgraded `-f`/`-F` filelist parser to recursive `parse_filelist()` with cycle guard, nested `-f`, `-y`/`-v`/`+libext+`/`--single-unit`, and `${ENV_VAR}`/`$ENV_VAR` expansion.
  - Added `--sim-json` structured simulation summary output (`status`, `engine`, `top`, `final_time_ns`, `events_processed`, `delta_cycles`, `waveform`, `errors`, `warnings`, `threads`, `uvm_mode`).
  - Added nightly GitHub Actions scorecard workflow (`.github/workflows/compliance.yml`).
- **Accellera UVM IEEE 1800.2-2020 Support (`T-038`, `T-040`):** `--with-uvm` automatically prefers `third_party/uvm-core/src` (with `-DUVM_NO_DPI` and automatic `uvm_pkg.sv` deduplication) and tracks index state in `.devsil_cache/uvm_core.stamp`. Added `--uvm-fast` for instant `<0.05s` clean-room `third_party/uvm/` iteration (`uvm_root::get()`, `uvm_report_server`, `uvm_severity`, `uvm_declare_p_sequencer`, `$time`-stamped log macros).
- **Module-Internal Signal Extraction (`T-040`):** `slang_adapter.cc` `extractSignals()` populates `mod.signals` with integral `VariableSymbol` / `NetSymbol` declarations, resolving backend `unknown signal` errors across OpenTitan and UVM tops.
- **Cleaner Human & AI Logs / Waveforms (`T-037`, `T-039`):**
  - Timestamp-deduplicated IEEE 1364 VCD output with `$comment` header metadata and `devsil_summary` footer (`events`, `xz_events`, `final_time_ns`).
  - Filtered non-error advisories from vendored `third_party/uvm-core/` (92.6% noise reduction on `mem-tb`: `1,197` → `89` diagnostics; all errors/fatals preserved).
- **GUI & CI (`T-036`):** Rebuilt `src/gui/waveform_viewer.html` (AXI/TileLink-UL grouping, 4-state rendering, cursor/zoom/search, `.fst` `fst2vcd` guidance banner); synced `docs/*.html` to `v0.2.0-dev`; added real **Slang `v12.2.0`** cached CI job (`build-and-test-slang`) in `.github/workflows/ci.yml`.
- **LLVM & Linter (`T-035`):** Sequential `always_ff` edge detection and unary ops (`~`, `!`) in `llvm_machine_emitter.cc`, hierarchical port lookup in `llvm_emitter.cc`, 15-rule `sv_linter.cc`, and OpenTitan `rv_timer_lite` FST specimen.

### Verification
- **Full CTest regression:** `29/29` suites PASSED (`120.74s`, real Slang v12.2 + LLVM 18 + Verilator 5.020).
- **`chipsalliance/sv-tests`:** `635/644` (`98.6%`) expected-pass with `--with-uvm`, `68/72` (`94.4%`) expected-fail rejected.
- **Real Open-Source Silicon & UVM:**
  - `lowRISC/opentitan`: `timer_core.sv` **PASS** (elab+sim + VCD), `uart_core.sv` **PASS** (elab, 8 modules), `opentitan.f` & `rv_timer.f` **PASS** (0 errors, backend `cache-hit`).
  - `pulp-platform/common_cells`: **`66/84` (`78.6%`)** SV modules **PASS** with `-y` + `+libext+.sv`.
  - `antmicro/verilator-uvm-example` (`--single-unit --with-uvm` + Accellera `uvm-core`): **PASS** (`0 errors, 1 warning`, `26` diagnostics, backend `cache-hit`).
  - `yuravg/uvm_tb_cross_bar` (`--with-uvm` + Accellera `uvm-core`): **PASS** (`0 errors, 1 warning`, `26` diagnostics).
  - 13-file UVM `mem-tb` (`--with-uvm` + Accellera `uvm-core`): **`0 errors`, `89` diagnostics, `Compile (opt-level 1): success` (`build/ll/tbench_top.ll`)**.
  - `antmicro/verilator-verification` (`--with-uvm`): `uvm-tests` `1/1`, `extra-uvm-features` `12/13`, `rand-types` `4/4`, `randomize` `2/2`.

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
