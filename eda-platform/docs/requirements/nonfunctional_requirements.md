# DevSil Non-Functional Requirements

> **Document purpose:** Capture performance, reliability, scalability, security, and maintainability targets for the MVP.
> **Status:** Proposed — awaiting Founder approval
> **Related:** `system_requirements.md`, `traceability_matrix.md`
> **Plan reference:** `docs/superpowers/plans/2026-11-26-architecture-baseline.md` Task 7 Step 3

---

## 1. Performance Requirements

### NFR-PERF-001 — Cold Startup Latency
The system shall start from process launch to first CLI prompt in ≤ 3 seconds on a reference machine (4 cores, 8 GiB RAM, NVMe SSD), measured across all subcommands.

**Measurement:** `time devsil --help`; repeated 5 times; report median.
**Component:** CLI-ORCH-01 · **Priority:** Must Have

### NFR-PERF-002 — Memory Ceiling
Peak resident set size (RSS) of any single DevSil process shall not exceed 2× peak RSS of an equivalent Verilator compilation run for the same design.

**Measurement:** `ps -o rss=` during benchmark ALU compile against verible baseline.
**Component:** All components · **Priority:** Must Have

### NFR-PERF-003 — Incremental Rebuild Time
After modifying a single source file, incremental rebuild time shall be ≤ 10% of full rebuild time for the same project.

**Measurement:** Full build → edit one line → incremental build; ratio computed by tooling.
**Component:** BUILD-SVC-01, BUILD-CACHE-01 · **Priority:** Must Have

### NFR-PERF-004 — Parallel Compile Scaling
Wall-clock time for compiling N independent modules shall approximate T₁ × ⌈N / min(N, core_count)⌉ where T₁ is serial time for one module.

**Measurement:** Benchmark with 8 independent adder modules; report speedup vs serial.
**Component:** BUILD-SVC-01 · **Priority:** Must Have

### NFR-PERF-005 — Simulation Throughput
A benchmark circuit executing 1 M clock cycles shall complete simulation within 60 seconds on reference hardware in `--mode performance`.

**Measurement:** Dual-port RAM benchmark running 1 M-cycle stimulus.
**Component:** SIM-RUNTIME-01 · **Priority:** Should Have

### NFR-PERF-006 — CI Pipeline Duration
Full regression suite including benchmark ALU compile + sim + cocotb tests shall complete within 5 minutes on a 16-core GitHub Actions runner.

**Measurement:** `.github/workflows/ci.yml` wall-clock reported per workflow run.
**Component:** CLI-ORCH-01, BUILD-SVC-01 · **Priority:** Should Have

---

## 2. Reliability Requirements

### NFR-REL-001 — Crash Recovery
If the process terminates unexpectedly (OOM, signal, panic), the cache database at `~/.devsil/cache.db` shall remain consistent (no partially written or corrupted entries).

**Mechanism:** Write-ahead logging in sled; transactional commit on each PUT.
**Component:** BUILD-CACHE-01 · **Priority:** Must Have

### NFR-REL-002 — Deterministic Output
Two identical builds with the same input files, options, and parallelism count shall produce byte-identical artifact hashes.

**Mechanism:** Content-hash keyed cache; no timestamps in hash input.
**Component:** BUILD-CACHE-01 · **Priority:** Must Have

### NFR-REL-003 — No Silent Data Loss
Cache eviction under memory pressure shall never silently drop an entry whose dependent build session is still active.

**Mechanism:** Reference-counted entries held by active sessions are protected from LRU eviction.
**Component:** BUILD-CACHE-01 · **Priority:** Must Have

### NFR-REL-004 — VCD File Integrity
On graceful shutdown or timeout, the VCD file shall contain either zero events or a complete event trace up to the last committed delta cycle; partial-incomplete VCD files are rejected by the parser.

**Component:** WAVEGEN-01 · **Priority:** Should Have

---

## 3. Scalability Requirements

### NFR-SCAL-001 — Project Size Support
The system shall handle projects containing up to 500 source files and 10 000 module instances without degradation beyond what linear complexity predicts.

**Target:** Sub-linear overhead < 20% above theoretical O(n log n) model.
**Component:** IR-CORE-01, BUILD-SVC-01 · **Priority:** Should Have

### NFR-SCAL-002 — Concurrent User Processes
Three concurrent `devsil build` invocations operating on the same project shall coordinate without deadlock or data corruption via file-lock semantics around the SQLite metadata store.

**Component:** BUILD-SVC-01 · **Priority:** Should Have

---

## 4. Security Requirements

### NFR-SEC-001 — No Untrusted Code Execution
The system shall never `dlopen()` or execute code loaded from unverified paths outside the project's own `.devsil/build/` directory tree.

**Component:** COMP-BACKEND-01, SIM-RUNTIME-01 · **Priority:** Must Have

### NFR-SEC-002 — Source File Path Validation
All source file paths read from configuration or CLI arguments shall be validated as absolute paths resolved against the project root; relative paths with `..` traversal shall be rejected.

**Component:** CLI-ORCH-01 · **Priority:** Must Have

### NFR-SEC-003 — Cache Service Isolation
The HTTP REST API exposed by BUILD-CACHE-01 shall bind exclusively to Unix domain socket (not TCP) and require the caller process to be UID-equal to the service owner.

**Component:** BUILD-CACHE-01 · **Priority:** Should Have

### NFR-SEC-004 — No Credential Leakage in Logs
Diagnostic output, JSON logs, and VCD headers shall never contain environment variable values, home directories, or absolute paths outside the project tree.

**Component:** CLI-ORCH-01 · **Priority:** Should Have

---

## 5. Maintainability Requirements

### NFR-MAINT-001 — Module Coupling Limit
No component may have direct dependencies on more than three other components' internal types; cross-component communication shall use defined interface traits only.

**Verification:** Code audit per component review gate.
**Component:** Architecture enforcement · **Priority:** Must Have

### NFR-MAINT-002 — Interface Stability
Public C++ headers and Python/Rust schemas marked `stable` shall not change signature between minor releases without a version bump in the schema namespace.

**Component:** CLI-ORCH-01, BUILD-SVC-01 · **Priority:** Should Have

### NFR-MAINT-003 — Diagnostic Uniqueness
Every diagnostic code (`ERROR-*`, `WARN-*`, `INFO-*`) shall be unique across all components; duplication detected at compile time via static assertion macro.

**Component:** HDL-FRONTEND-01, BUILD-SVC-01 · **Priority:** Should Have

---

## 6. Portability Requirements

### NFR-PORT-001 — Target Platform
MVP shall compile and run on x86_64 Linux (Ubuntu 22.04+) and aarch64 Linux (same distro). Windows and macOS support deferred to Q3.

**Component:** CLI-ORCH-01, COMP-BACKEND-01 · **Priority:** Must Have

### NFR-PORT-002 — Toolchain Dependency Floor
Build shall succeed with GCC ≥ 12 or Clang ≥ 15, CMake ≥ 3.22, Python ≥ 3.11, Rust ≥ 1.70 — no dependency on compiler extensions beyond C++20 standard.

**Component:** Build system configuration · **Priority:** Must Have

---

## 7. Observability Requirements

### NFR-OBS-001 — Structured Logging
All lifecycle events (cache hit/miss, job enqueue/dequeue, sim region transitions) shall emit structured records at INFO level.

**Format:** JSON when `--json-log` flag present; human-readable otherwise.
**Component:** CLI-ORCH-01 · **Priority:** Should Have

### NFR-OBS-002 — Timing Telemetry
Each build phase shall record wall-clock nanoseconds; `devsil profile` exposes these as cumulative breakdowns.

**Component:** BUILD-SVC-01 · **Priority:** Optional

---

## 8. Non-Functional Requirements Summary

| Category | Must Have | Should Have | Optional |
|----------|-----------|-------------|----------|
| Performance | 3 | 3 | 0 |
| Reliability | 3 | 1 | 0 |
| Scalability | 0 | 2 | 0 |
| Security | 2 | 2 | 0 |
| Maintainability | 1 | 2 | 0 |
| Portability | 2 | 0 | 0 |
| Observability | 0 | 1 | 1 |
| **Total** | **11** | **13** | **1** |

---

*Status: PROPOSED — Non-functional requirements baseline locked pending Founder review.*
