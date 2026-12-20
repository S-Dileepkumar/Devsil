# DevSil System Requirements

> **Document purpose:** Capture system-level capabilities required of DevSil MVP — what the system must do from an end-to-end perspective.
> **Status:** Proposed — awaiting Founder approval
> **Related:** `functional_requirements.md`, `nonfunctional_requirements.md`, `traceability_matrix.md`
> **Plan reference:** `docs/superpowers/plans/2026-11-26-architecture-baseline.md` Task 7 Step 1

---

## 1. Derived From Specifications

| Source | Section | Relevance |
|--------|---------|-----------|
| Product Definition | §3 (Unified RTL-to-Simulation Workbench) | Defines MVP scope, target languages, simulation features |
| Component Architecture | All modules | Interface contracts define capability boundaries |
| Execution Model | Scheduling regions, delta-cycle mechanics | Simulation correctness guarantees |
| Data Model | 19 entities | Persistence and state management needs |

---

## 2. Functional System Requirements

### SYS-FUNC-001 — SV Source Input
The system shall accept one or more SystemVerilog source files as input, identified by absolute path or relative path within a project directory.

**Priority:** Must Have · **Component:** CLI-ORCH-01, HDL-FRONTEND-01 · **Test Strategy:** Unit test per file extension; integration test against sample design

### SYS-FUNC-002 — Module Hierarchy Recognition
The system shall parse top-level module declarations and instantiate hierarchy for nested module instances, resolving port bindings across hierarchies.

**Priority:** Must Have · **Component:** HDL-FRONTEND-01, IR-CORE-01 · **Test Strategy:** Integration test using a 3-level hierarchy design

### SYS-FUNC-003 — Incremental Compilation
The system shall recompile only those compilation units whose input content-hash has changed since the previous build, returning cached results for unchanged inputs.

**Priority:** Must Have · **Component:** BUILD-SVC-01, BUILD-CACHE-01 · **Test Strategy:** Differential benchmark measuring time delta between full and incremental rebuilds

### SYS-FUNC-004 — VCD Waveform Output
The system shall emit Value Change Dump (VCD) format waveforms for all signals under observation during simulation, writeable to a user-specified path.

**Priority:** Must Have · **Component:** WAVEGEN-01, SIM-RUNTIME-01 · **Test Strategy:** Parse generated VCD for structural validity (version, date, timescale, $var sections)

### SYS-FUNC-005 — Quick / Performance Mode Selection
The system shall support two optimization modes selectable via CLI flag (`--mode quick` or `--mode performance`), where quick prioritizes compile speed and performance prioritizes simulation speed.

**Priority:** Should Have · **Component:** CLI-ORCH-01, COMP-BACKEND-01 · **Test Strategy:** Measure compile time and sim throughput difference on ALU benchmark between modes

### SYS-FUNC-006 — Parallel Compilation
The system shall execute independent compilation jobs concurrently up to a configurable parallelism limit (`--jobs N`), respecting dependency ordering.

**Priority:** Must Have · **Component:** BUILD-SVC-01 · **Test Strategy:** Stress test with 8+ independent modules verifying wall-clock reduction scales with core count

### SYS-FUNC-007 — Delta-Cycle Accurate Simulation
The system shall implement IEEE 1800 scheduling semantics for Active → Event → NBA → Restart regions, correctly handling combinational feedback loops without infinite delta cycling.

**Priority:** Must Have · **Component:** SIM-RUNTIME-01 · **Test Strategy:** Regression suite including SR latch, ring oscillator guard, and metastability test pattern

### SYS-FUNC-008 — Timeout Protection
The system shall enforce a configurable wall-clock timeout (default 60 s) and halt simulation with status `TIMEOUT` if exceeded.

**Priority:** Must Have · **Component:** SIM-RUNTIME-01 · **Test Strategy:** Inject infinite loop stimulus and verify exit code after timeout period

---

## 3. Operational System Requirements

### SYS-OP-001 — Project Initialization
The system shall initialize a new project with `devsil init <path>` creating the standard directory layout (`src/`, `tb/`, `.devsil/`) and `devsil.toml` configuration file.

**Priority:** Should Have · **Component:** CLI-ORCH-01 · **Test Strategy:** Verify directory structure and config content post-init

### SYS-OP-002 — Configuration File Parsing
The system shall read project configuration from `devsil.toml` supporting fields: `project.name`, `build.opt_level`, `build.mode`, `build.max_parallelism`, `sim.top_module`, `sim.duration_ns`.

**Priority:** Must Have · **Component:** CLI-ORCH-01 · **Test Strategy:** Round-trip test reading/writing valid and invalid TOML configurations

### SYS-OP-003 — Diagnostic Reporting
The system shall output structured diagnostic messages (error, warning, info) during both compile and simulate operations, with source-file line/column references when available.

**Priority:** Must Have · **Component:** HDL-FRONTEND-01, BUILD-SVC-01 · **Test Strategy:** Parse synthetic error injection producing known diagnostic codes

### SYS-OP-004 — JSON Structured Logs
The system shall emit machine-parseable JSON log entries on stdout when `--json-log` is provided, including timestamps, levels, component names, and relevant payload data.

**Priority:** Should Have · **Component:** CLI-ORCH-01 · **Test Strategy:** Pipe output through `jq` and assert field presence

### SYS-OP-005 — Exit Code Semantics
The system shall return exit code 0 on success, non-zero on failure, with distinct codes for: parse error (1), runtime error (2), simulation failure (3), timeout (4).

**Priority:** Must Have · **Component:** CLI-ORCH-01 · **Test Strategy:** Verify each exit code against its trigger condition

---

## 4. Interface System Requirements

### SYS-IF-001 — CLI Subcommand Structure
The system shall expose commands: `init`, `compile`, `sim`, `build`, `regression`, `report`, `profile`. Each command accepts `--help` and exits 0 with usage text.

**Priority:** Must Have · **Component:** CLI-ORCH-01 · **Test Strategy:** Invoke each command with `--help`; assert zero exit and presence of command name in output

### SYS-IF-002 — Cache Service Connectivity
The cache service (BUILD-CACHE-01) shall be accessible via Unix domain socket at `/tmp/devsil-cache.sock` by default, with HTTP REST API conforming to OpenAPI 3.0 spec documented in repository.

**Priority:** Must Have · **Component:** BUILD-CACHE-01 · **Test Strategy:** Health-check endpoint returns 200 OK with version string

### SYS-IF-003 — Verilator Compat Boundary
When `--compat verilator` is specified, the system shall spawn Verilator as an external process (never linking), communicate via stdin/stdout pipe protocol, and return compiled artifacts matching Verilator's output format.

**Priority:** Optional (post-MVP gate) · **Component:** COMP-BACKEND-01 · **Test Strategy:** Compare DevSil compat-mode output byte-for-byte against reference Verilator output for identical SV input

---

## 5. Non-Functional System Requirements (Summary)

Detailed in `nonfunctional_requirements.md`. Key metrics:
- Startup latency < 3 seconds from cold to first command prompt
- Memory ceiling ≤ 2× peak Verilator RSS for equivalent designs
- Incremental rebuild time ≤ 10% of full rebuild for single-module change
- Full CI pipeline duration ≤ 5 minutes on a 16-core runner for benchmark ALU

---

## 6. Out-of-Scope Items

The following are explicitly excluded from MVP system requirements:

| Item | Rationale | Target Phase |
|------|-----------|-------------|
| Synthesis output (netlist, SDF) | Requires different backend entirely | Post-MVP |
| Formal verification | Requires theorem prover integration | Q3+ |
|STA timing analysis | Requires timing library integration | Q3+ |
| UVM testbench support | Requires heavyweight OOP framework | Q4+ |
| GUI frontend | Not aligned with script-first philosophy | TBD |
| Multi-project workspace | Adds indirection complexity | TBD |
| FST waveform format | VCD sufficient for MVP; FST deferred | Q3 |

---

*Status: PROPOSED — System requirements baseline locked pending Founder review.*
