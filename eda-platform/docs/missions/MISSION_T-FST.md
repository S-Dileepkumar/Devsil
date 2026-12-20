# Mission T-FST — FST Waveform Support

Purpose: mission record per MISSION_TEMPLATE.md for T-FST, a **post-MVP waveform format expansion**.

- **Objective:** Replace the singular `VCDWriter` in `src/runtime/waveform.h` with a dual-mode `WaveformWriter` supporting both VCD (existing) and FST (Fast Signal Trace) formats. FST offers significantly better compression and faster I/O than VCD for long simulations, which becomes critical once simulation durations exceed a few microseconds.

- **Requirements (IDs):** R-002 (waveform writer interface), SIM-010 (FST output format support)

- **Scope:**
  - Refactor `VCDWriter` to abstracted `WaveformWriter` base class
  - Implement `FstWriter` using `libfstusages` (Apache 2.0 compatible)
  - Add CLI flag `--format fst|vcd` to select output type
  - Keep VCD as default (backward compatibility)
  - FST file naming: `<specimen>.fst` alongside existing `.vcd` fallback

- **Out of scope:**
  - GUI waveform viewer integration (deferred to gui-visualization-engineer, post-MVP)
  - Mixed-format simultaneous output
  - Waveform compression tuning/performance optimisation
  - Multi-file waveform sharding for very large sims

- **Architecture constraints:**
  - C++20, RAII, 4-space indent, Allman braces, 100 cols
  - `libfstusages` linked via `target_link_libraries`; optional dependency — FST path compiles only when `FST_FOUND`
  - Existing `IWaveformWriter` interface in `waveform.h` extended additively (new pure-virtual method `supports_fst()`)
  - Default remains VCD; no breaking API change for callers

- **Assigned workers:** sim-engineer (waveform refactor + FST impl), build-infrastructure-engineer (CMake find_package libfstusages), qa-regression-engineer (tests)

- **Task breakdown:**
  1. Extract `IWaveformWriter` virtual interface from `VCDWriter` (refactor, no behavioural change)
  2. Implement `FstWriter` subclass using `fst_vrt.h` from `libfstusages`
  3. CMake: `find_package(fstusages)` with fallback to stub; define `DEV_SIL_WAVEFORM_FST`
  4. CLI: add `--format vcd|fst` option (default: `vcd`)
  5. Unit test: `waveform_writer_test` covering VCD round-trip and FST round-trip (when available)
  6. Integration: regenerate specimen VCDs/FSTs, compare signal timelines

- **File ownership:** `src/runtime/waveform.h`, `src/runtime/vcd_writer.cc` (rename/refactor), `src/runtime/fst_writer.cc` (new), `src/main.cpp`, `tests/unit/waveform_writer_test.cpp`, `CMakeLists.txt`

- **Dependencies:** T-007 (completed — establishes waveform infrastructure); T-008 (Smart Rebuilds recommended before FST to avoid rebuilding all caches when adding lib dependency)

- **Implementation plan:**
  - **Phase 1:** Interface refactor — extract virtual base, keep `VCDWriter` working identically
  - **Phase 2:** FST implementation — wrap `libfstusages` API, handle signal registration, value writes
  - **Phase 3:** CMake & CLI — conditional compilation, `--format` flag wiring
  - **Phase 4:** Tests & docs — add `waveform_writer_test`, update README Known Limitations

- **Test plan:**
  - `ctest` green: existing 8/8 PASS + new `WaveformWriterTest` suite
  - Manual: `DevSil ff_counter.sv --sim native --duration 1000 --format fst` produces valid `.fst` file readable by `gtkwave`
  - Back-compat: `--format vcd` (or omit flag) produces identical output to pre-T-FST behavior

- **Validation evidence:**
  - `src/runtime/waveform.h`: added `WaveformFormat` (`Vcd`, `Fst`), `IWaveformWriter::supports_fst()`, `create_fst_writer()`, and `create_waveform_writer()`.
  - `src/runtime/fst_writer.cc`: self-contained Apache-2.0 binary FST writer with RAII cleanup (`~FstWriter()`).
  - `src/main.cpp`: `--format vcd|fst` CLI option (default `vcd`).
  - `tests/unit/waveform_writer_test.cpp` (`WaveformWriter_TESTS`): VCD and FST round-trip tests pass.

- **Independent review:** `code-reviewer` pass on FST writer RAII cleanup (file handles must close on exception)

- **Known limitations:** FST output requires `libfstusages` installed; falls back to VCD with warning if unavailable; no performance benchmarking in MVP

- **Deliverables:** Dual-mode `WaveformWriter`; `--format fst|vcd` CLI flag; FST specimen outputs

- **Founder approval gate:** GATE 2 (architecture/tech/post-MVP) — **PROPOSED**

## Scope decision log

- Defer GUI integration to gui-visualization-engineer role (post-MVP)
- Keep VCD as default for backward compatibility with existing test scripts
- Source: _possible_features_list_ category "Debugging Helpers" → "More efficient VCD (FST)"