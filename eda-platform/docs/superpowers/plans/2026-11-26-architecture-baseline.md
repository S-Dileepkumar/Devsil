# EDA Platform Architecture Baseline — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Establish comprehensive engineering architecture for DevSil (modular RTL-to-simulation EDA workbench) that translates the approved MVP vision into implementation-ready specifications without writing any production code.

**Architecture:** Modular 5-layer design — CLI Orchestrator → Frontend (Slang) → IR → Compiler Backend (LLVM) → Runtime (C++ event-driven simulator), separated by defined interfaces, with Rust cache service and Python test framework as supporting layers.

**Tech Stack:** CMake + Ninja build, C++20 runtime/IR, Rust cache service, Python CLI, Slang SV frontend, LLVM JIT/AOT backend, VCD waveform output.

**Spec:** `docs/architecture/product-definition.md` — implements "Unified RTL-to-Simulation Workbench" (Option 4) with 6-month MVP scope. Status: PENDING FOUNDER APPROVAL.

## Global Constraints

- No product implementation code; architecture documents only
- All technical claims tagged as Fact, Finding, Estimate, or Assumption
- No assumptions about unverified tool capabilities
- External engine versions pinned to known stable releases
- Architectural decisions require Founder sign-off before implementation
- Verilator GPLv2 can run as external process but must not be linked

## Review Focus

| Input Class | Failure Mode | Expected Behavior |
|-------------|--------------|-------------------|
| Multi-file SV designs with hierarchical modules | Port mismatch during elaboration | Clear diagnostic with source locations |
| Large RTL designs (>100k lines) | Memory exhaustion during compilation | Cache eviction, streaming processing |
| Incremental rebuild scenarios | Stale artifacts after dependency change | Content-addressed invalidation triggers full recompile |
| Mixed Verilog/SystemVerilog sources | Language feature incompatibility | Frontend rejects unsupported features with explicit error |
| Concurrent CI builds | Race conditions on shared cache | Mutex-protected cache operations, atomic commits |

---

### Task 1: Research Documents (Mission 001 Gap Fill)

**Files:**
- Create: `docs/research/eda_landscape.md`
- Create: `docs/research/open_source_engine_matrix.md`
- Create: `docs/research/workflow_pain_points.md`
- Create: `docs/research/product_candidates.md`
- Create: `docs/research/technical_feasibility.md`
- Create: `docs/research/licensing_risk_register.md`

**Interfaces:**
- Consumes: Product definition requirements, ECC command guidance
- Produces: Foundational research base for architecture decisions

- [ ] **Step 1: Create eda_landscape.md**
  Document commercial tools (Synopsys, Cadence, Siemens), open-source alternatives, market segmentation, growth trends. Tag findings.

- [ ] **Step 2: Create open_source_engine_matrix.md**
  Catalog Slang, Yosys, CIRCT/Arcilator, Verilator, Icarus, ghdl with capabilities, licenses, limitations. Compare against our spec needs.

- [ ] **Step 3: Create workflow_pain_points.md**
  Research common RTL developer frustrations: compile times, error messages, incremental build gaps, tool fragmentation. Source from public forums/papers where possible.

- [ ] **Step 4: Create product_candidates.md**
  Present the 5 candidate products from product-definition.md with detailed evaluation criteria matrix.

- [ ] **Step 5: Create technical_feasibility.md**
  Assess feasibility per subsystem: parser complexity, simulation semantics, performance targets, team skills gap. Flag unknowns requiring spike.

- [ ] **Step 6: Create licensing_risk_register.md**
  Map all third-party licenses (Apache 2.0, GPL v2, BSD, MIT, LGPL). Identify conflicts, derivative work risks, attribution requirements.

---

### Task 2: System Architecture Document

**Files:**
- Create: `docs/architecture/system_architecture.md`
- Create: `docs/architecture/diagrams/overview.mmd`
- Create: `docs/architecture/diagrams/components.mmd`
- Create: `docs/architecture/diagrams/data_model.mmd`
- Create: `docs/architecture/diagrams/lifecycle.mmd`

**Interfaces:**
- Consumes: Research documents from Task 1, product definition
- Produces: Top-level system view with boundary definitions

- [ ] **Step 1: Define top-level components**
  9 components: CLI Orchestrator, Slang Frontend Adapter, IR Layer, Compiler Backend, Simulation Runtime, Cache Service, Build Service, Waveform Generator, Test Framework.

- [ ] **Step 2: Create high-level architecture diagram** (Mermaid overview.mmd)
  User → CLI → Build/Runtime → Frontend → IR → Backend → Runtime → Waveforms, with Cache servicing Build and Runtime.

- [ ] **Step 3: Document each subsystem's responsibilities**
  For each component: primary, secondary, exclusion responsibilities plus communication pattern.

- [ ] **Step 4: Verify MVP boundary compliance**
  Confirm no UVM, synthesis, STA, GDS inclusion. Flag Q2+ expansion points explicitly.

---

### Task 3: Component Architecture & Module Contracts

**Files:**
- Create: `docs/architecture/component_architecture.md`

**Interfaces:**
- Consumes: Component list from Task 2
- Produces: Detailed interface contracts for each subsystem

- [ ] **Step 1: Define module contract template**
  Standard format: ID, purpose, responsibilities, public interface, inputs/outputs, errors, threading, performance, logging, testing.

- [ ] **Step 2: Document CLI Orchestrator contract** (CLI-ORCH-01)
  Python/Typer, commands: compile, sim, build, regression, profile, report. Inputs: CLI args, project config. Outputs: exit codes, JSON logs.

- [ ] **Step 3: Document Frontend Adapter contract** (HDL-FRONTEND-01)
  C++20 wrapper over Slang API. Inputs: source paths, flags. Outputs: parse trees, diagnostics, AST handles. Exception-based error capture.

- [ ] **Step 4: Document IR Layer contract** (IR-CORE-01)
  C++20, custom lightweight IR for MVP. Inputs: parsed AST nodes. Outputs: IR graph with transformation hooks. MLIR eval gated for Q2.

- [ ] **Step 5: Document Compiler Backend contract** (COMP-BACKEND-01)
  C++20 LLVM binding wrapper. Inputs: IR module, target triplet, opt level. Outputs: object files, JIT symbols. AOT first, JIT post-MVP.

- [ ] **Step 6: Document Runtime Engine contract** (SIM-RUNTIME-01)
  C++20 event loop scheduler. Inputs: compiled binary, testbench stimulus. Outputs: sim status, waveforms, coverage data. Single-threaded first.

- [ ] **Step 7: Document Cache Service contract** (BUILD-CACHE-01)
  Rust 1.70+, HTTP/gRPC or Unix socket. Inputs: artifact hashes + metadata. Outputs: hit/miss + artifact path. LRU eviction.

- [ ] **Step 8: Document Build Service contract** (BUILD-SVC-01)
  C++20 dependency graph + job scheduler. Inputs: project manifest, changed files. Outputs: build plan + parallel job queue.

- [ ] **Step 9: Document Waveform Generator contract** (WAVEGEN-01)
  C++20 VCD writer. Inputs: signal events + timestamps. Outputs: .vcd files. FST deferred to Q3.

- [ ] **Step 10: Document Test Framework contract** (TEST-FRAME-01)
  Python pytest plugin + cocotb integration. Inputs: test suite dir, sim binary. Outputs: pass/fail reports, coverage metrics.

---

### Task 4: Core Data Models

**Files:**
- Create: `docs/architecture/data_model.md`

**Interfaces:**
- Consumes: Component contracts from Task 3
- Produces: Entity model with relationships and type definitions

- [ ] **Step 1: Define EDAProject model**
  id(UUID), name, path, created_at, updated_at, config(BuildConfig), sources(List[SourceFile]), modules(List[Module])

- [ ] **Step 2: Define SourceFile model**
  id(UUID), path(Path), language(Enum), content_hash(sha256), last_modified, dependencies(List[id])

- [ ] **Step 3: Define CompilationUnit model**
  id(UUID), source_file, compile_options, ir_module(opaque handle), status(Enum), cached(bool)

- [ ] **Step 4: Define Module model**
  id(UUID), name, source_file, parameters(List), ports(List), instances(List), signals(List)

- [ ] **Step 5: Define Port, Parameter, Signal sub-models**
  Port: name, direction, width, type. Parameter: name, default_value, type. Signal: name, width, type, drivers.

- [ ] **Step 6: Define Instance model**
  id(UUID), module_ref, instance_name, port_bindings(Map[string→Signal.id])

- [ ] **Step 7: Define DesignHierarchy model**
  Tree: root = top module, children = child instances, containment mapping.

- [ ] **Step 8: Define configuration models**
  BuildConfig: opt_level, mode(quick/performance), parallelism. SimulationConfig: top_module, testbench, duration, waveforms_enabled. EngineJob: inputs, outputs, dependencies, status, timing_info.

- [ ] **Step 9: Document entity-relationship relationships**
  Project→Sources→CompilationUnits. Module→Ports/Parameters/Signals/Instances. Instance→PortBindings→Signals.

---

### Task 5: Engine Integration Specifications

**Files:**
- Create: `docs/architecture/engine_integration.md`

**Interfaces:**
- Consumes: Technology stack from product definition
- Produces: Integration contract per external engine

- [ ] **Step 1: Document Slang Integration**
  Repo: MikePopoloski/slang, Apache 2.0, pin 2.x stable. Static lib link. C++ API wrapper in HDL-FRONTEND-01. Exception-based diagnostics.

- [ ] **Step 2: Document LLVM Integration**
  llvm-project, Apache 2.0 w/ LLVM exception. Pin LLVM 17+. C++ API wrapper in COMP-BACKEND-01. AOT-native objects first.

- [ ] **Step 3: Document Verilator Compatibility Mode**
  GPLv2 — separate process only. subprocess spawning via BUILD-SVC-01. stdin/stdout/stderr piping. Never link.

- [ ] **Step 4: Document Rust Cache Service**
  Own implementation. axum + serde + sled. HTTP REST API on Unix domain socket. Concurrency via RwLock.

- [ ] **Step 5: Document Waveform Libraries**
  VCD custom writer (own code). FST library evaluation deferred to Q3.

---

### Task 6: Execution Model & Lifecycle

**Files:**
- Create: `docs/architecture/execution_model.md`

**Interfaces:**
- Consumes: Component contracts from Task 3
- Produces: State machines and sequence flows

- [ ] **Step 1: Define build pipeline state machine**
  States: Idle → Parsing → Elaborating → CachingCheck → Compiling → Linking → Ready. Transitions: file-change, cache-miss, dep-update.

- [ ] **Step 2: Define simulation execution flow**
  Sequence: CLI → Build svc → Cache check → Compile if needed → Runtime load → Stimulus → Delta-cycle event loop → Waveform capture → Results.

- [ ] **Step 3: Define caching decision logic**
  Hash(source_files + options) → key. Store compiled artifacts + serialized IR. LRU eviction with size limit.

- [ ] **Step 4: Document error recovery paths**
  Parse errors → user return + halt. Cache corruption → invalidate + retry. Runtime crash → signal handlers + partial VCD save.

---

### Task 7: Requirements Documentation

**Files:**
- Create: `docs/requirements/system_requirements.md`
- Create: `docs/requirements/functional_requirements.md`
- Create: `docs/requirements/nonfunctional_requirements.md`
- Create: `docs/requirements/traceability_matrix.md`

**Interfaces:**
- Consumes: All architecture documents from Tasks 2-6
- Produces: Traceable, testable requirement set

- [ ] **Step 1: Write System Requirements (SYS)**
  Format: SYS-NNN — Description [PRIORITY]. Cover: SV input, module hierarchy, incremental build, VCD output, quick/performance modes, parallel compile.

- [ ] **Step 2: Write Functional Requirements by category**
  GUI-NNN (CLI commands, output format, progress). HDL-NNN (SV parsing, semantics, diagnostics). ENG-NNN (compilation, IR gen, optimization). VER-NNN (sim execution, assertion checking). INF-NNN (build orchestration, caching, parallelism).

- [ ] **Step 3: Write Non-Functional Requirements**
  Startup <3s. Memory ≤2x Verilator peak. Compile speed ≥1.5x Verilator on ALU benchmark (aspirational). Incremental <10% full rebuild. Parallelism: all cores.

- [ ] **Step 4: Create Traceability Matrix**
  Columns: Req ID | Text | Component | Test Strategy | Status. One row per requirement traced to architecture component.

---

### Task 8: Architecture Decision Records

**Files:**
- Create: `docs/decisions/ADR-001-language-choice.md`
- Create: `docs/decisions/ADR-002-cli-framework.md`
- Create: `docs/decisions/ADR-003-engine-selection.md`
- Create: `docs/decisions/ADR-004-internal-data-model.md`
- Create: `docs/decisions/ADR-005-plugin-architecture.md`
- Create: `docs/decisions/ADR-006-build-system.md`
- Create: `docs/decisions/ADR-007-testing-strategy.md`
- Create: `docs/decisions/ADR-008-verilator-compat-mode.md`

**Format:** Title | Status (Proposed/Accepted) | Context | Decision | Consequences | Alternatives considered

- [ ] **Step 1: ADR-001 — Programming Languages**
  C++20 for perf-critical, Python for orchestration, Rust for concurrency. Alternatives: Rust-only (slower dev), Go (less EDA ecosystem).

- [ ] **Step 2: ADR-002 — CLI/Orchestrator Framework**
  Python + Typer for MVP. Desktop GUI deferred to post-MVP. Rationale: scriptable, cloud-deployable, rapid iteration.

- [ ] **Step 3: ADR-003 — Engine Selection**
  Frontend=Slang, Backend=LLVM, Runtime=Custom C++. Justification: best balance of maturity vs. control. Alternatives evaluated.

- [ ] **Step 4: ADR-004 — Internal Data Model / IR**
  Custom lightweight IR for MVP. MLIR evaluation gate at Q2 with measured performance need. More control, easier debugging.

- [ ] **Step 5: ADR-005 — Plugin Architecture**
  Python extension points for verification plugins. C++ ABI stability reserved for future native plugins.

- [ ] **Step 6: ADR-006 — Build System**
  CMake + Ninja. Industry standard, excellent parallelism, broad ecosystem. Alternatives: Bazel (complex), Meson (less HPC adoption).

- [ ] **Step 7: ADR-007 — Testing Strategy**
  TDD enforced. Unit tests per module, integration per pipeline stage, differential vs Verilator on benchmarks.

- [ ] **Step 8: ADR-008 — Verilator Compatibility Mode**
  Run as external process (GPLv2 safe). No linking. stdin/stdout/stderr pipe interface. Separate process boundary documented.

---

### Task 9: Architectural Review & Validation

**Files:**
- Create: `docs/reviews/arch-review-001.md`

**Interfaces:**
- Consumes: All architecture documents from Tasks 1-8
- Produces: Independent validation report

- [ ] **Step 1: Check for circular dependencies**
  Verify no mutual component dependencies. Lower-level components may not depend on higher-level.

- [ ] **Step 2: Identify oversized components**
  Flag single components with >3 distinct responsibilities. Suggest splits.

- [ ] **Step 3: Review unclear interfaces**
  Check all public interfaces for ambiguous types, missing error cases, undocumented preconditions.

- [ ] **Step 4: License review**
  Verify no GPL-code linking. Document all third-party license terms.

- [ ] **Step 5: Testability audit**
  Flag components without mockable interfaces or clear unit test strategies.

- [ ] **Step 6: External engine risk assessment**
  Per dependency: availability, maintenance activity, version lock-in risk.

- [ ] **Step 7: MVP incrementality check**
  Each milestone produces independently valuable software? Verify.

- [ ] **Step 8: Propose architecture freeze sequence**
  Freeze 1: CLI + Frontend interfaces (Week 2). Freeze 2: IR + Runtime interfaces (Week 6). Freeze 3: Full system interfaces (Week 10).

---

## Self-Review Checklist

1. **Spec coverage:** Every MVP feature in product-definition.md has architectural backing?
2. **Step scan:** Is each step actionable and unambiguous?
3. **Type consistency:** Do interface names match across tasks?
4. **Review Focus:** Are all five failure modes covered by test strategy?
5. **Proportion:** Is the plan proportionate to the architecture specification scope?

---

## Execution Handoff

Plan complete and saved to `docs/superpowers/plans/2026-11-26-architecture-baseline.md`. Please review the plan. Which execution approach would you prefer?

- **Subagent-driven** — Fresh subagent implements each task, fresh reviewer checks before next one starts, whole-branch review at end. Most thorough; costs fresh context per task and review.
- **Native** — Implement every task myself in this session, then one fresh reviewer on the most capable model checks the whole branch. Cheapest and fastest; no independent review until end. Runs well with mid-tier session model since the plan carries the design.

For this plan I recommend **Native**, because tasks are largely documentation-focused with low interdependency risk, and output is reviewed by Founder before any implementation begins anyway. Does the plan capture what you want?

---

*This plan establishes the foundation for all subsequent development. Once approved, these documents serve as the authoritative reference for the engineering organization.*

**Status:** PENDING FOUNDER REVIEW AND APPROVAL
