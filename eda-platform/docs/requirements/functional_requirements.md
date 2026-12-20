# DevSil Functional Requirements

> **Document purpose:** Decompose system capabilities into per-component functional requirements categorized by subsystem area.
> **Status:** Proposed — awaiting Founder approval
> **Related:** `system_requirements.md`, `traceability_matrix.md`
> **Plan reference:** `docs/superpowers/plans/2026-11-26-architecture-baseline.md` Task 7 Step 2

---

## 1. GUI / CLI Requirements (CLI-ORCH-01)

| ID | Requirement | Priority | Acceptance Criterion |
|----|-------------|----------|---------------------|
| CLI-001 | `devsil init <dir>` creates project skeleton and writes `devsil.toml` | Must Have | Directory listing matches expected layout; TOML parses cleanly |
| CLI-002 | `devsil compile [options]` triggers incremental compilation of project | Must Have | Returns exit 0 on success; writes artifact to build dir or cache |
| CLI-003 | `devsil sim [options]` runs simulation of current build artifacts | Must Have | Produces VCD output when configured; exits 0 on pass |
| CLI-004 | `devsil build [options]` builds entire project graph including testbenches | Must Have | Completes all upstream compilation before linking phase |
| CLI-005 | `devsil regression [pattern]` runs full test suite matching glob pattern | Should Have | Returns aggregate pass/fail summary; exit code reflects failures |
| CLI-006 | `devsil report [run-id]` prints structured summary of last build/sim | Should Have | Outputs table with compile time, sim time, coverage stubs |
| CLI-007 | `devsil profile [cmd]` emits timing breakdown per pipeline stage | Optional | Prints per-stage milliseconds; valid for any build/sim command |
| CLI-008 | All subcommands accept `--help` and display contextual usage text | Must Have | Man-page style help rendered for every command |
| CLI-009 | Progress reported to stderr as structured lines: `[COMPILE] module_name: phase/status/time` | Should Have | Machine-parseable prefix matches regex `\[[A-Z]+\]\s+\S+:\s+\S+` |
| CLI-010 | `--json-log` flag enables structured JSON on stdout for each lifecycle event | Should Have | Piped through `jq .type` yields list of strings |

---

## 2. HDL Frontend Requirements (HDL-FRONTEND-01)

| ID | Requirement | Priority | Acceptance Criterion |
|----|-------------|----------|---------------------|
| HDL-001 | Parser accepts SystemVerilog-2017 subset covering IEEE 1800-2017 §4–§12 | Must Have | Compiles all examples in testbench/specimen directory |
| HDL-002 | Parser rejects unsupported constructs with explicit diagnostic codes | Must Have | Known unsupported feature produces code `UNSUPPORTED-NNN` with message |
| HDL-003 | Module declarations produce AST nodes with name, ports, parameters, bodies | Must Have | Traverse AST of sample module; verify node count matches declaration |
| HDL-004 | Port direction inference correct for `input`/`output`/`inout` keywords | Must Have | Check port.direction enum value equals keyword used in source |
| HDL-005 | Parameter overrides preserved through instantiation hierarchy | Must Have | Top-level parameter value flows to leaf instance default |
| HDL-006 | Compile-time constants evaluated during elaboration when possible | Should Have | Constant-folded expressions appear as literal values in IR |
| HDL-007 | Include file resolution respects `-I` paths from build config | Must Have | `$include "common.svh"` resolves correctly given include path |
| HDL-008 | Preprocessor macros (`define`, `ifdef`, `ifndef`, `else`, `endif`) handled | Must Have | Conditional blocks included/excluded per macro state |

---

## 3. Engine / Compiler Requirements (IR-CORE-01, COMP-BACKEND-01)

| ID | Requirement | Priority | Acceptance Criterion |
|----|-------------|----------|---------------------|
| ENG-001 | IR represents modules as directed graphs with signal edges | Must Have | Serialize IR of sample design; verify graph nodes and edges match source |
| ENG-002 | Procedural block lowering transforms `always_comb`/`always_ff` to IR ops | Must Have | Lowered IR contains op nodes corresponding to each procedural statement |
| ENG-003 | Non-blocking assignment schedules delayed updates for NBA region | Must Have | `<=` assignment not reflected in active-region read until NBA processes |
| ENG-004 | LLVM IR emitted conforms to target triple from build config | Must Have | Object file linked for specified architecture (x86_64 / aarch64) |
| ENG-005 | Optimization level 0 emits unoptimized LLVM IR; level 3 applies O3 passes | Should Have | Disassembly comparison shows instruction count reduction at higher opt levels |
| ENG-006 | Symbol table exported to runtime linker so that `top_module` callable | Must Have | Runtime dlopen retrieves `_start_sim()` entry point successfully |
| ENG-007 | Inline Verilator compat mode delegates compilation to external verilator process | Must Have | In compat mode, output object file is structurally compatible with cocotb harness |

---

## 4. Verification Requirements (SIM-RUNTIME-01, WAVEGEN-01, TEST-FRAME-01)

| ID | Requirement | Priority | Acceptance Criterion |
|----|-------------|----------|---------------------|
| VER-001 | Delta-cycle scheduler advances simulation time in nanosecond increments | Must Have | `$time` returns monotonically increasing integer ns from epoch |
| VER-002 | Posedge clock detection triggers always_ff blocks on low→high transition | Must Have | Flip-flop driven by clock edge captures input value at crossing instant |
| VER-003 | Continuous assign statements re-evaluate whenever RHS signal changes | Must Have | Driving a wire changes driven net value immediately in Active region |
| VER-004 | VCD file adheres to IEEE 1800 §20 VCD format specification | Must Have | VCD file parsed by reference VCD viewer without errors |
| VER-005 | cocotb-based tests can import simulator binary and drive/receive signals | Must Have | Minimal `test_adder.py` passes assertion on adder output |
| VER-006 | Assertion failures captured by hvl assertions yield named FAIL diagnostics | Must Have | `$assertoff` or `$finish` on failed assertion stops sim and reports |
| VER-007 | Coverage stub records line-hit booleans per source file | Should Have | `devsil report --coverage` prints per-file covered/uncovered counts |
| VER-008 | Infinite delta-loop detected and halted with `INFINITE_LOOP` status | Must Have | Feedback-loop circuit halts after MAX_DELTA_CYCLES with clear error |

---

## 5. Infrastructure Requirements (BUILD-SVC-01, BUILD-CACHE-01)

| ID | Requirement | Priority | Acceptance Criterion |
|----|-------------|----------|---------------------|
| INF-001 | Build graph computed from module-instance dependencies without cycles | Must Have | DAG construction succeeds; fails fast with cycle diagnostic if present |
| INF-002 | Independent compilation jobs scheduled on separate worker threads | Must Have | Wall-clock time for N independent modules ≈ time for 1 module × ⌈N/Cores⌉ |
| INF-003 | Content-addressed cache key derived from SHA-256 of (all input sources + options) | Must Have | Identical inputs always produce same hash; differing input changes hash |
| INF-004 | Cache GET returns hit with artifact path or miss with null | Must Have | First run populates cache; second run retrieves artifact without recompile |
| INF-005 | LRU eviction triggers when cache size exceeds configured max_bytes | Should Have | Cache size capped at `CACHE_MAX_BYTES` (default 4 GiB); oldest entries evicted |
| INF-006 | Build session metadata persisted to SQLite at completion | Should Have | `build_sessions` row written with status, timing, hit/miss counts |
| INF-007 | Concurrent builds from separate processes coordinate via file-lock or socket lock | Should Have | Two simultaneous builds on same project produce consistent results, no corruption |

---

## 6. Error Handling Requirements

| ID | Requirement | Priority | Acceptance Criterion |
|----|-------------|----------|---------------------|
| ERR-001 | Parse error at line N reports file path, line number, column, and description | Must Have | Diagnostic message contains all four location fields |
| ERR-002 | Missing module referenced by instance emits ERROR-UNDEFINED-MODULE diagnostic | Must Have | Unresolved module reference causes compile failure with specific code |
| ERR-003 | Type mismatch on port binding emits ERROR-TYPE-MISMATCH diagnostic | Must Have | Width incompatibility reported during elaboration |
| ERR-004 | Cache file corruption detected; cache entry invalidated and recompiled | Should Have | Write garbage bytes to cache file; next access recomputes and overwrites |
| ERR-005 | Sim timeout triggers graceful shutdown, partial VCD flushed to disk | Must Have | Timed-out sim leaves incomplete but parseable VCD file |

---

## 7. Requirements Summary by Priority

| Priority | Count | Coverage |
|----------|-------|----------|
| Must Have | 31 | Core simulation, compilation, caching, CLI surface |
| Should Have | 12 | Diagnostics polish, reporting, concurrency safeguards |
| Optional | 3 | Profiling, Verilator compat mode, extended reporting |

**Total: 46 functional requirements across 5 categories.**

---

*Status: PROPOSED — Functional requirements baseline locked pending Founder review.*
