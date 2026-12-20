# DevSil Requirements Traceability Matrix

> **Document purpose:** Map every requirement to its owning component and test strategy, enabling coverage audits and impact analysis.
> **Status:** Proposed — awaiting Founder approval
> **Related:** `system_requirements.md`, `functional_requirements.md`, `nonfunctional_requirements.md`
> **Plan reference:** `docs/superpowers/plans/2026-11-26-architecture-baseline.md` Task 7 Step 4

---

## 1. Legend

| Column | Description |
|--------|-------------|
| Req ID | Unique requirement identifier |
| Text | One-line summary of the requirement |
| Type | System (SYS), Functional (CLI/HDL/ENG/VER/INF), Non-Functional (NFR), Error (ERR) |
| Priority | Must Have / Should Have / Optional |
| Component | Primary owning component(s) |
| Test Strategy | How compliance is verified |
| Status | Proposed · Accepted · Deferred |

---

## 2. System Requirements Traceability

| Req ID | Text | Type | Priority | Component | Test Strategy | Status |
|--------|------|------|----------|-----------|---------------|--------|
| SYS-FUNC-001 | SV source input accepted | SYS | Must Have | CLI-ORCH-01, HDL-FRONTEND-01 | Unit + integration test | Proposed |
| SYS-FUNC-002 | Module hierarchy recognition | SYS | Must Have | HDL-FRONTEND-01, IR-CORE-01 | Integration test 3-level hierarchy | Proposed |
| SYS-FUNC-003 | Incremental compilation | SYS | Must Have | BUILD-SVC-01, BUILD-CACHE-01 | Differential benchmark | Proposed |
| SYS-FUNC-004 | VCD waveform output | SYS | Must Have | WAVEGEN-01, SIM-RUNTIME-01 | VCD structural parse test | Proposed |
| SYS-FUNC-005 | Quick/performance mode selection | SYS | Should Have | CLI-ORCH-01, COMP-BACKEND-01 | Mode comparison benchmark | Proposed |
| SYS-FUNC-006 | Parallel compilation | SYS | Must Have | BUILD-SVC-01 | Stress test 8+ modules | Proposed |
| SYS-FUNC-007 | Delta-cycle accurate simulation | SYS | Must Have | SIM-RUNTIME-01 | SR latch + ring oscillator tests | Proposed |
| SYS-FUNC-008 | Timeout protection | SYS | Must Have | SIM-RUNTIME-01 | Infinite loop injection test | Proposed |
| SYS-OP-001 | Project initialization | SYS | Should Have | CLI-ORCH-01 | Directory layout verification | Proposed |
| SYS-OP-002 | Configuration file parsing | SYS | Must Have | CLI-ORCH-01 | TOML round-trip test | Proposed |
| SYS-OP-003 | Diagnostic reporting | SYS | Must Have | HDL-FRONTEND-01, BUILD-SVC-01 | Synthetic error injection | Proposed |
| SYS-OP-004 | JSON structured logs | SYS | Should Have | CLI-ORCH-01 | jq field assertion | Proposed |
| SYS-OP-005 | Exit code semantics | SYS | Must Have | CLI-ORCH-01 | Trigger-condition mapping test | Proposed |
| SYS-IF-001 | CLI subcommand structure | SYS | Must Have | CLI-ORCH-01 | Help command invocation test | Proposed |
| SYS-IF-002 | Cache service connectivity | SYS | Must Have | BUILD-CACHE-01 | Health-check endpoint test | Proposed |
| SYS-IF-003 | Verilator compat boundary | SYS | Optional | COMP-BACKEND-01 | Byte-for-byte artifact compare | Proposed |

---

## 3. Functional Requirements Traceability

### CLI-ORCH-01

| Req ID | Text | Priority | Test Strategy | Status |
|--------|------|----------|---------------|--------|
| CLI-001 | init creates project skeleton | Must Have | Directory listing verify | Proposed |
| CLI-002 | compile triggers incremental build | Must Have | Exit-code-based success check | Proposed |
| CLI-003 | sim runs simulation | Must Have | VCD presence + exit code | Proposed |
| CLI-004 | build runs entire graph | Must Have | Artifact completeness check | Proposed |
| CLI-005 | regression runs test suite | Should Have | Aggregate pass/fail assertion | Proposed |
| CLI-006 | report prints summary | Should Have | Table format validation | Proposed |
| CLI-007 | profile emits timing | Optional | Per-stage ms assertion | Proposed |
| CLI-008 | All commands accept --help | Must Have | Help invocation test | Proposed |
| CLI-009 | Progress stderr lines | Should Have | Regex prefix match test | Proposed |
| CLI-010 | --json-log structured output | Should Have | jq type-field assertion | Proposed |

### HDL-FRONTEND-01

| Req ID | Text | Priority | Test Strategy | Status |
|--------|------|----------|---------------|--------|
| HDL-001 | Parse SV-2017 subset | Must Have | Specimen compilation suite | Proposed |
| HDL-002 | Reject unsupported with codes | Must Have | UNSUPPORTED-NNN code check | Proposed |
| HDL-003 | Module AST nodes produced | Must Have | AST traversal node count | Proposed |
| HDL-004 | Port direction correct | Must Have | Enum equality assertion | Proposed |
| HDL-005 | Parameter override preserved | Must Have | Leaf instance value check | Proposed |
| HDL-006 | Compile-time constants folded | Should Have | Literal-value IR inspection | Proposed |
| HDL-007 | Include file resolution | Must Have | $include resolves correctly | Proposed |
| HDL-008 | Preprocessor macros handled | Must Have | Conditional block inclusion test | Proposed |

### IR-CORE-01, COMP-BACKEND-01

| Req ID | Text | Priority | Test Strategy | Status |
|--------|------|----------|---------------|--------|
| ENG-001 | IR directed graph representation | Must Have | Graph serialization round-trip | Proposed |
| ENG-002 | Procedural lowering to ops | Must Have | IR op-node correspondence | Proposed |
| ENG-003 | NBA delayed scheduling | Must Have | Active-region read before NBA | Proposed |
| ENG-004 | LLVM IR target triple conformant | Must Have | Object arch matching config | Proposed |
| ENG-005 | Opt levels O0/O3 | Should Have | Disassembly instruction count | Proposed |
| ENG-006 | Symbol table exported | Must Have | dlopen _start_sim() success | Proposed |
| ENG-007 | Verilator compat external spawn | Must Have | Compat-mode cocotb harness load | Proposed |

### SIM-RUNTIME-01, WAVEGEN-01, TEST-FRAME-01

| Req ID | Text | Priority | Test Strategy | Status |
|--------|------|----------|---------------|--------|
| VER-001 | Delta-cycle ns precision | Must Have | $time monotonic assertion | Proposed |
| VER-002 | Posedge clock detection | Must Have | Flip-flop edge capture test | Proposed |
| VER-003 | Continuous assign re-evaluation | Must Have | Wire drive response test | Proposed |
| VER-004 | VCD IEEE 1800 §20 compliant | Must Have | VCD viewer parse test | Proposed |
| VER-005 | cocotb binary import | Must Have | test_adder.py assertion | Proposed |
| VER-006 | HVL assertion failure capture | Must Have | $assertoff trigger test | Proposed |
| VER-007 | Coverage line-hit stubs | Should Have | report --coverage counts | Proposed |
| VER-008 | Infinite delta-loop halt | Must Have | Feedback-loop MAX_DELTA test | Proposed |

### BUILD-SVC-01, BUILD-CACHE-01

| Req ID | Text | Priority | Test Strategy | Status |
|--------|------|----------|---------------|--------|
| INF-001 | DAG without cycles | Must Have | Cycle diagnostic on cyclic input | Proposed |
| INF-002 | Parallel job scheduling | Must Have | Wall-clock scaling measurement | Proposed |
| INF-003 | Content-addressed SHA-256 key | Must Have | Identical-input hash consistency | Proposed |
| INF-004 | Cache GET hit/miss response | Must Have | First-run populate + second-run retrieve | Proposed |
| INF-005 | LRU eviction at max_bytes | Should Have | Cache size cap enforcement test | Proposed |
| INF-006 | Session metadata persisted | Should Have | build_sessions row write verify | Proposed |
| INF-007 | Concurrent build coordination | Should Have | Two-process write race test | Proposed |

### Error Handling (ERR-*)

| Req ID | Text | Priority | Test Strategy | Status |
|--------|------|----------|---------------|--------|
| ERR-001 | Parse error location fields | Must Have | 4-field presence assertion | Proposed |
| ERR-002 | Missing module diagnostic | Must Have | ERROR-UNDEFINED-MODULE code check | Proposed |
| ERR-003 | Type mismatch diagnostic | Must Have | ERROR-TYPE-MISMATCH code check | Proposed |
| ERR-004 | Cache corruption recovery | Should Have | Garbage-byte overwrite test | Proposed |
| ERR-005 | Sim timeout graceful flush | Must Have | Incomplete-but-parseable VCD check | Proposed |

---

## 4. Non-Functional Requirements Traceability

| Req ID | Text | Type | Priority | Component | Test Strategy | Status |
|--------|------|------|----------|-----------|---------------|--------|
| NFR-PERF-001 | Startup latency ≤ 3 s | NFR | Must Have | CLI-ORCH-01 | `time devsil --help` median | Proposed |
| NFR-PERF-002 | Memory ≤ 2× Verilator | NFR | Must Have | All | RSS comparison benchmark | Proposed |
| NFR-PERF-003 | Incremental ≤ 10% of full | NFR | Must Have | BUILD-SVC-01, CACHE | Edit-and-rebuild ratio | Proposed |
| NFR-PERF-004 | Parallel scaling proportional | NFR | Must Have | BUILD-SVC-01 | N-module speedup measurement | Proposed |
| NFR-PERF-005 | 1M-cycle sim < 60 s | NFR | Should Have | SIM-RUNTIME-01 | Dual-port RAM benchmark | Proposed |
| NFR-PERF-006 | CI pipeline ≤ 5 min | NFR | Should Have | CLI/BUILD SVC | GitHub Actions workflow timing | Proposed |
| NFR-REL-001 | Crash cache consistency | NFR | Must Have | BUILD-CACHE-01 | WAL integrity verification | Proposed |
| NFR-REL-002 | Deterministic output | NFR | Must Have | BUILD-CACHE-01 | Hash identity double-build | Proposed |
| NFR-REL-003 | No silent data loss | NFR | Must Have | BUILD-CACHE-01 | Active-session protection test | Proposed |
| NFR-REL-004 | VCD file integrity | NFR | Should Have | WAVEGEN-01 | Parser rejection of partial VCD | Proposed |
| NFR-SCAL-001 | 500 files / 10K instances | NFR | Should Have | IR-CORE-01, BUILD | Scale benchmark | Proposed |
| NFR-SCAL-002 | 3 concurrent processes | NFR | Should Have | BUILD-SVC-01 | Concurrency stress test | Proposed |
| NFR-SEC-001 | No untrusted exec | NFR | Must Have | COMP-BACKEND-01 | Path-validation audit | Proposed |
| NFR-SEC-002 | Source path validation | NFR | Must Have | CLI-ORCH-01 | Traversal-path rejection test | Proposed |
| NFR-SEC-003 | Cache socket isolation | NFR | Should Have | BUILD-CACHE-01 | Unix-domain binding verification | Proposed |
| NFR-SEC-004 | No credential leakage | NFR | Should Have | CLI-ORCH-01 | Log-scan regex audit | Proposed |
| NFR-MAINT-001 | Max 3 direct dep deps | NFR | Must Have | Arch enforcement | Static-analysis audit | Proposed |
| NFR-MAINT-002 | Interface stability | NFR | Should Have | CLI/BUILD SVC | Schema version bump check | Proposed |
| NFR-MAINT-003 | Unique diag codes | NFR | Should Have | HDL, BUILD SVC | Compile-time static assert | Proposed |
| NFR-PORT-001 | x86_64/aarch64 Linux | NFR | Must Have | CLI, COMP | Cross-target CI matrix | Proposed |
| NFR-PORT-002 | Toolchain floors | NFR | Must Have | Build system | Minimal-toolchain build test | Proposed |
| NFR-OBS-001 | Structured logging | NFR | Should Have | CLI-ORCH-01 | Log-format parsing test | Proposed |
| NFR-OBS-002 | Timing telemetry | NFR | Optional | BUILD-SVC-01 | Profile command metric check | Proposed |

---

## 5. Coverage Summary

| Category | Count | Must Have | Should Have | Optional |
|----------|-------|-----------|-------------|----------|
| System (SYS) | 16 | 13 | 3 | 0 |
| Functional – CLI | 10 | 6 | 3 | 1 |
| Functional – HDL | 8 | 7 | 1 | 0 |
| Functional – ENG | 7 | 6 | 1 | 0 |
| Functional – VER | 8 | 7 | 1 | 0 |
| Functional – INF | 7 | 4 | 3 | 0 |
| Error (ERR) | 5 | 3 | 1 | 0 |
| Non-Functional (NFR) | 23 | 11 | 13 | 1 |
| **Grand Total** | **84** | **53** | **26** | **2** |

---

## 6. Gap Analysis

### Uncovered Risk Areas

| Gap | Impact | Recommended Action |
|-----|--------|-------------------|
| No NFR covering graceful signal handling (SIGINT, SIGTERM) | Process may leave partial artifacts | Add NFR-GRACE-001 post-review |
| No requirement on network-bound cache replication | Multi-host builds undefined | Covered by SYS-IF-003 deferred gate |
| No requirement on disk-space budget | Cache could grow unbounded | INF-005 LRU eviction is the control mechanism |
| No formal acceptance criteria threshold values for NFR-PERF-005/006 | Benchmarks are aspirational | Finalize after first benchmark run |

---

*Status: PROPOSED — Traceability matrix baseline locked pending Founder review.*
