# DevSil System Architecture

> **Document purpose:** Top-level system view defining component boundaries, interfaces, and MVP scope for the Unified RTL-to-Simulation Workbench.
> **Status:** Proposed — awaiting Founder approval
> **Related:** `product-definition.md` Section 3, `research/product_candidates.md` Option 4

---

## 1. Architectural Overview

DevSil is a modular, multi-language EDA workbench that transforms SystemVerilog source into simulation artifacts with integrated incremental compilation, waveform output, and test verification. The architecture follows a five-layer pipeline separated by explicitly defined interfaces:

```
┌─────────────────────────────────────────────────────────────────────┐
│                        USER INTERFACE                              │
│                   Python CLI Orchestrator                           │
│                  (Typer + JSON logging)                             │
└───────────────────────────┬─────────────────────────────────────────┘
                            │ devsil compile / sim / build
                            ▼
┌─────────────────────────────────────────────────────────────────────┐
│                         ORCHESTRATION LAYER                          │
│               Build Service (C++20) + Cache Service (Rust)           │
│            Dependency graph · Job scheduling · Artifact caching      │
└───────────────────┬───────────────────────────────┬─────────────────┘
                    │                               │
    ┌───────────────▼───────┐         ┌─────────────▼───────────┐
    │   FRONTEND ADAPTER     │         │    CACHE SERVICE         │
    │  (Slang C++ Wrapper)   │◄────────┤ (axum / sled / serde)    │
    │  Parse → AST → IR      │  HIT/MISS │ Content-addressed        │
    └───────────┬───────────┘         └───────────────────────────┘
                │
                ▼
┌─────────────────────────────────────────────────────────────────────┐
│                            IR LAYER                                  │
│                     Lightweight SV IR (C++20)                         │
│              Module graphs · Signals · Procedural blocks              │
└───────────────────┬───────────────────────────────┬─────────────────┘
                    │                               │
    ┌───────────────▼───────┐         ┌─────────────▼───────────┐
    │  COMPILER BACKEND      │         │  WAVEFORM GENERATOR      │
    │  (LLVM binding wrapper)│         │  (VCD writer, C++20)     │
    │  IR → Native Object    │         │  Signal events → .vcd    │
    └───────────┬───────────┘         └───────────────────────────┘
                │
                ▼
┌─────────────────────────────────────────────────────────────────────┐
│                        RUNTIME LAYER                                 │
│               Event-Driven Simulator (C++20)                         │
│          Delta-cycle scheduler · Stimulus runner · Coverage collect   │
└───────────────────┬───────────────────────────────┬─────────────────┘
                    │                               │
    ┌───────────────▼───────┐         ┌─────────────▼───────────┐
    │   TEST FRAMEWORK       │         │  EXTERNAL TOOLS          │
    │  (cocotb + pytest)     │         │  (Verilator compat mode) │
    │  Python TB · Assertions │         │  subprocess only, GPLv2  │
    └───────────────────────┘         └───────────────────────────┘
```

---

## 2. Component Inventory (9 Components)

| ID | Component | Language | Primary Responsibility | Communication |
|----|-----------|----------|----------------------|---------------|
| CLI-ORCH-01 | CLI Orchestrator | Python | Command dispatch, user interaction, progress reporting | Stdout/stderr, JSON logs |
| HDL-FRONTEND-01 | Slang Frontend Adapter | C++20 | SV source parsing, AST generation, diagnostic capture | Shared library (libslang adapter) |
| IR-CORE-01 | IR Layer | C++20 | Lightweight IR representation, transformation hooks | In-process calls |
| COMP-BACKEND-01 | Compiler Backend | C++20 | LLVM IR emission, AOT compilation, symbol resolution | Library call; Verilator via subprocess |
| SIM-RUNTIME-01 | Simulation Runtime | C++20 | Event-driven execution, delta-cycle scheduling | In-process; receives compiled binary |
| BUILD-CACHE-01 | Cache Service | Rust | Content-addressed artifact storage, LRU eviction | Unix domain socket (HTTP/gRPC) |
| BUILD-SVC-01 | Build Service | C++20 | Dependency graph construction, parallel job scheduling | RPC to Cache; calls Runtime |
| WAVEGEN-01 | Waveform Generator | C++20 | VCD file output from signal events | In-process calls from Runtime |
| TEST-FRAME-01 | Test Framework | Python | cocotb integration, assertion checking, coverage | Subprocess launch of simulator |

---

## 3. Layer Responsibilities

### 3.1 CLI Orchestrator (CLI-ORCH-01)

**Primary responsibility:** Translate user intent (CLI commands) into orchestrated build and simulation workflows. Commands: `compile`, `sim`, `build`, `regression`, `profile`, `report`.

**Secondary responsibilities:** Progress reporting, structured JSON logging, configuration loading.

**Exclusion:** Does not perform any compilation or simulation logic directly.

**Communication pattern:** Stdout/stderr for terminal output; JSON log stream for CI consumption.

---

### 3.2 Slang Frontend Adapter (HDL-FRONTEND-01)

**Primary responsibility:** Provide a clean C++ facade over the Slang SystemVerilog parser API. Accept source paths and flags; produce parsed ASTs and diagnostics.

**Secondary responsibilities:** Source location preservation, exception-to-error conversion, compilation unit management.

**Exclusion:** Does not interpret semantics beyond parsing; semantic analysis deferred to IR layer.

**Communication pattern:** Exception-based error capture wrapped into structured diagnostic objects returned to caller.

---

### 3.3 IR Layer (IR-CORE-01)

**Primary responsibility:** Represent the parsed SV design as a lightweight intermediate representation suitable for code generation and simulation.

**Secondary responsibilities:** IR transformation hooks (planned for Q2+), diagnostic enrichment.

**Exclusion:** No optimization passes in MVP; no MLIR/LLVM IR in MVP (custom IR only).

**Communication pattern:** In-process object model; opaque handles passed between components.

---

### 3.4 Compiler Backend (COMP-BACKEND-01)

**Primary responsibility:** Transform the custom IR into native machine code via LLVM AOT compilation. Produce position-independent object files linkable into the runtime.

**Secondary responsibilities:** Verilator compatibility mode (GPLv2-safe external process), JIT evaluation (post-MVP gate).

**Exclusion:** Never links against GPLv2 code; runs Verilator strictly as external process.

**Communication pattern:** Library interface to LLVM; subprocess spawning for compatibility mode.

---

### 3.5 Simulation Runtime (SIM-RUNTIME-01)

**Primary responsibility:** Execute compiled hardware models using an event-driven, delta-cycle accurate scheduler. Accept stimulus and produce simulation results.

**Secondary responsibilities:** Coverage collection stubs, simulation time tracking, signal event emission to waveform generator.

**Exclusion:** No concurrency in MVP (single-threaded scheduler); no UVM in MVP.

**Communication pattern:** Receives compiled binary; emits signal events to WAVEGEN-01; returns exit status and metrics.

---

### 3.6 Cache Service (BUILD-CACHE-01)

**Primary responsibility:** Store and retrieve compiled artifacts keyed on content hashes. Implement LRU eviction under size limits. Provide race-free concurrent access.

**Secondary responsibilities:** Cache integrity validation, stale artifact cleanup.

**Exclusion:** Does not perform compilation or analysis; purely a data store.

**Communication pattern:** HTTP REST API over Unix domain socket; JSON request/response.

---

### 3.7 Build Service (BUILD-SVC-01)

**Primary responsibility:** Construct dependency graphs from project sources, determine what needs rebuilding, schedule parallel compilation jobs respecting dependencies.

**Secondary responsibilities:** Incremental rebuild orchestration, cache hit/miss resolution, timing instrumentation.

**Exclusion:** Does not parse sources or generate code; delegates to frontend adapter and compiler backend.

**Communication pattern:** Queries BUILD-CACHE-01 via HTTP; invokes HDL-FRONTEND-01 and COMP-BACKEND-01; feeds results to SIM-RUNTIME-01.

---

### 3.8 Waveform Generator (WAVEGEN-01)

**Primary responsibility:** Write VCD-format waveform files from simulated signal events. Maintain hierarchical signal naming consistent with design structure.

**Secondary responsibilities:** Signal filtering, time compression metadata (future).

**Exclusion:** FST format support deferred to Q3. No interactive waveform viewer.

**Communication pattern:** In-process callback from SIM-RUNTIME-01; writes to filesystem.

---

### 3.9 Test Framework (TEST-FRAME-01)

**Primary responsibility:** Integrate cocotb and pytest to run verification testbenches against the DevSil simulator. Collect pass/fail results and coverage metrics.

**Secondary responsibilities:** Test suite discovery, result aggregation, CI report generation.

**Exclusion:** Does not implement HVL assertions or UVM constructs in MVP.

**Communication pattern:** Launches simulator as subprocess; reads stdout and VCD files; produces pytest XML reports.

---

## 4. MVP Boundary Verification

### 4.1 Explicitly OUT of Scope for MVP

| Item | Reason | Future Path |
|------|--------|-------------|
| UVM compliance | 6-month effort alone; scope explosion | Q2–Q3 with PyUVM or custom lite variant |
| Synthesis / GDSII flow | Requires fundamental new engine set | Use OpenLane externally if needed |
| STA (Static Timing Analysis) | Separate engineering discipline | Post-MVP expansion |
| FST waveform format | Requires external library evaluation | Q3 |
| JIT compilation | High complexity, lower priority than AOT | Post-MVP |
| MLIR/ARCilator backend | Evaluation gated behind measured need | Q2 spike |
| Multi-threaded scheduling | Single-threaded first for correctness | Q3+ |
| GUI / interactive waveform viewer | Desktop app outside CLI-first mandate | Post-MVP |

### 4.2 Expansion Points (Documented)

| Timeframe | Expansion Area | Gate Condition |
|-----------|---------------|----------------|
| Q2 | Incremental compilation optimization | MVP baseline performance validated |
| Q2 | MLIR evaluation spike | Measured IR limitations confirmed |
| Q3 | Assertion checking + coverage reporting | Core simulation cycle stable |
| Q3 | FST waveform support | Library evaluation passes quality bar |
| Q3 | Parallel scheduler (multi-threaded) | Single-threaded correctness proven |
| Q4 | Plugin system (Python extension points) | Stable C++ ABI established |
| Year 2 | UVM-lite verification framework | Strong user demand validated |
| Year 2 | CI/CD marketplace integration | Cloud hosting architecture decided |

---

## 5. Failure Mode Coverage

The architecture supports the following failure modes identified in the plan's Review Focus table:

| Input Class | Detection Point | Mitigation |
|-------------|----------------|------------|
| Multi-file SV with port mismatches | HDL-FRONTEND-01 diagnostic aggregation | Clear source locations + context |
| Large designs (>100k LOC) | BUILD-CACHE-01 eviction + streaming | Memory-bounded processing |
| Incremental rebuild after dep change | BUILD-SVC-01 hash invalidation | Content-addressed keys catch staleness |
| Mixed Verilog/SV incompatibility | HDL-FRONTEND-01 feature gating | Frontend rejects unsupported features explicitly |
| Concurrent CI builds | BUILD-CACHE-01 mutex protection | Atomic commit operations |

---

*Status: PROPOSED — Awaiting Founder architectural review and sign-off.*
