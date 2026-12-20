# Mission T-010 — Multi-Language Support: Unified Model for Mixed HDL Languages

Purpose: mission record per MISSION_TEMPLATE.md for T-010 (§15 of the EDA project document).

- **Objective:** Implement multi-language support that merges different hardware description languages (SystemVerilog, Verilog, VHDL, etc.) into a unified internal model with seamless signal crossing at language boundaries.

- **Requirements (IDs):** HDL-001 (Verilog subset parser), HDL-006 (constant folding)

- **Scope:**
  - Unified IR representation for multiple HDL languages
  - Language boundary signal passing
  - Cross-language module instantiation
  - Shared preprocessor macro handling

- **Out of scope:**
  - VHDL-2008 features (deferred)
  - Mixed-language testbench support in detail
  - Language-specific synthesis directives

- **Architecture constraints:**
  - IR contract preserved (additive changes only)
  - Slang parser for SystemVerilog; separate parsers for other languages
  - C++20, RAII, 4-space indent, Allman braces, 100 cols

- **Assigned workers:** hdl-compiler-engineer (parsers), elaboration-engineer (IR), qa-regression-engineer (tests)

- **Task breakdown:**
  1. ~~Extend IR with language identifier per module~~ → Phase 1 done 2026-12-10: `HdlLang` enum + `IRModule::lang` (additive; default `SystemVerilog`), stamped in `slang_adapter.cc` `detectLang()` from the module definition's source-file extension (Slang `SourceManager::getFileName(DefinitionSymbol::location)`).
  2. ~~Implement Verilog parser for HDL-001 subset~~ → Phase 2 done 2026-12-10: no new parser — Slang (the Apache-2.0 frontend already linked) natively ingests Verilog-2001/2005 `.v` files; the "Verilog path" is Slang routing + the language tag. (Scope decision log: "Focus on Verilog as the primary secondary language"; routing via Slang confirmed by user 2026-12-10.)
  3. ~~Cross-language signal binding mechanism~~ → Phase 3 done 2026-12-10: mixed-language elaboration lands in one `CompileUnit` through the existing Slang frontend; `child_modules` / `InstanceDef` links span the `.sv`→`.v` boundary unchanged (verified by `MixedLangTest.MixedSpecimenParsesIntoUnifiedIr`).
  4. ~~Test mixed-language specimens~~ → Phase 4 done 2026-12-10: `tests/specimens/mixed_top.sv` + `mixed_sub.v` (plain Verilog-2001 style, no SV features); `tests/unit/mixed_lang_test.cpp` (`MixedLang_TESTS`) asserts unified IR, per-module language tags, cross-language instantiation link, and port-width survival across the boundary.

- **File ownership:** `src/frontend/`, `src/core/ir.h` (additive), `tests/specimens/`

- **Dependencies:** T-008 (dependency tracking for cross-language modules)

- **Implementation plan:**
  - **Phase 1:** IR language tag extension
  - **Phase 2:** Verilog parser implementation
  - **Phase 3:** Signal binding across languages
  - **Phase 4:** Mixed-language test specimens

- **Test plan:**
  - `ctest` green: `verilog_parser_test`, `mixed_lang_test`
  - Cross-language instantiation verification
  - Signal value consistency check

- **Validation evidence:** Phase 1–4 implemented + verified 2026-12-10
  (routing decision "Verilog via Slang" confirmed by user).
  - `HdlLang` enum + `IRModule::lang` added to `src/core/ir.h` (additive,
    default `SystemVerilog`; GATE 3 not triggered).
  - `slang_adapter.cc` stamps the tag at both module-construction sites
    (instantiated + never-instantiated definitions) via `detectLang()`.
  - Specimens `mixed_top.sv` (SV) + `mixed_sub.v` (Verilog-2001 style) added;
    `mixed_lang_test.cpp` (`MixedLang_TESTS`) asserts unified IR, per-module
    tags, cross-language instance link, port-width survival; pure-`.v`
    specimen tags `Verilog`. Registered in `tests/CMakeLists.txt` with
    `WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}` (mirrors the parity test).
  - Evidence: `ctest -R MixedLang` PASSED (0.10s, 2/2 test cases); full
    regression **15/15 PASSED** (174.02s) — no regression across
    frontend/analysis/compiler/runtime suites.

- **Founder approval gate:** GATE 2 — **approved 2026-12-07 (unblocked)**,
  recorded on the task board; dependency T-008 COMPLETED 2026-12-06.

- **Independent review:** code-reviewer pass on parser implementation

- **Integration:** integration-release-manager validates cross-language VCD output

- **Known limitations:** Verilog parser covers subset only (routed via Slang — no
  hand-rolled parser; Slang's Verilog-2001/2005 ingest is the subset); VHDL
  deferred; the CLI accepts a single source file positionally, so mixed
  multi-file input is exercised at the API level (`parse({top, sub})`) as the
  `MixedLang_TESTS` does — multi-file CLI is out of scope for this mission.

- **Deliverables:** Multi-language frontend capability; unified IR model

- **Founder approval gate:** GATE 2 — **PROPOSED**

## Scope decision log

- Focus on Verilog as the primary secondary language (common industry use case)
- VHDL support deferred to T-011 milestone
- Source: _possible_features_list_ category "Mixing Languages & Models"