# Technical Feasibility Assessment

> **Document purpose:** Assess per-subsystem feasibility of the proposed DevSil architecture, identifying risks, unknowns, and spike requirements.
> **Status:** Finding (engineering assessment)
> **Related:** `product-definition.md` Section 3 (Architecture), `open_source_engine_matrix.md`

---

## 1. Summary Verdict

| Subsystem | Feasibility | Risk Level | Confidence | Spike Required? |
|-----------|------------|------------|------------|-----------------|
| Slang Frontend Adapter | High | Low | High | No — API well-documented |
| Custom IR Layer | Medium | Medium | Medium | Yes — sizing spike needed |
| LLVM Backend Integration | Medium-High | Medium | Medium-High | Partial — JIT complexity unproven |
| C++ Event-Driven Runtime | High | Medium | Medium | Yes — scheduler design needs validation |
| Rust Cache Service | High | Low | High | No — standard patterns apply |
| Python CLI Orchestrator | High | Low | High | No — straightforward integration |
| VCD Waveform Output | High | Low | High | No — format is well-defined |
| Incremental Build System | Medium | High | Medium | **Yes — critical path** |

**Overall MVP Feasibility: FEASIBLE** with 2 high-priority spikes recommended before Milestone 2 implementation begins.

---

## 2. Subsystem-by-Subsystem Analysis

### 2.1 Slang Frontend Adapter (HDL-FRONTEND-01)

**Feasibility: HIGH**

Slang provides a mature, well-documented C++ API for SystemVerilog parsing. The adapter layer is straightforward: wrap Slang's `slang::source::SourceManager`, `slang::ast::Compilation`, and diagnostic APIs in a thin C++ facade.

**Known challenges:**
- Exception-based error handling requires careful wrapping to avoid ABI issues across compilation boundaries
- Source location mapping must be preserved through all intermediate representations
- Slang version upgrades may introduce API changes; abstraction layer mitigates this

**Spike: Not required.** A basic parse-and-print demo can be written in <1 day to validate the adapter pattern.

---

### 2.2 Custom IR Layer (IR-CORE-01)

**Feasibility: MEDIUM**

Designing a lightweight IR that captures enough SV semantics for simulation while being tractable to implement is the most architecturally uncertain component. Key decisions:
- How to represent procedural blocks (always_ff, always_comb, initial)?
- How to model clock domain crossing?
- How to represent hierarchical expressions?

**Known challenges:**
- SV semantics are complex (timing control, event triggers, dynamic arrays, classes)
- MVP scope limits which features need IR representation
- IR design decisions early in development will constrain later optimization passes

**Spike: REQUIRED.** Before detailed IR design, produce a "Hello World" IR that represents a simple counter module end-to-end. Validate that the IR captures sufficient semantics for event-driven simulation. Target: 2-week spike.

**Unknowns requiring resolution:**
- Can a simplified IR (no full class system, limited dynamic constructs) cover the target SV subset?
- What is the minimum set of operations needed for delta-cycle accurate simulation?

---

### 2.3 LLVM Backend Integration (COMP-BACKEND-01)

**Feasibility: MEDIUM-HIGH**

LLVM 17+ provides stable C++ APIs for both AOT codegen (to native object files) and JIT compilation (MCJIT / ORC JIT). The adapter wraps LLVM's Module, IRBuilder, and TargetMachine abstractions.

**Known challenges:**
- AOT compilation pipeline is well-understood but non-trivial to integrate
- JIT compilation adds significant complexity (dynamic code generation, symbol resolution); gated to post-MVP
- LLVM dependency size (~500MB build tree) increases build times significantly
- Cross-compilation to different target triplets requires LLVM target registration

**Mitigation strategy:**
- AOT-first approach: compile to static library, link at runtime
- Use LLVM's existing SV-related work (if any) as reference, not dependency
- Pin LLVM version; use vcpkg or submodule for reproducibility

**Spike: PARTIAL.** An LLVM hello-world backend can validate the integration path in <3 days. Full integration spike deferred until IR-CORE-01 is designed.

---

### 2.4 C++ Event-Driven Runtime (SIM-RUNTIME-01)

**Feasibility: HIGH (for MVP subset)**

A delta-cycle accurate event-driven simulator for a restricted SV subset is a well-understood problem with known implementations (Verilator, Icarus). The key architectural challenge is designing a scheduler that supports incremental rebuild without semantic redefinition.

**Known challenges:**
- Delta-cycle semantics must precisely match IEEE 1800 SystemVerilog scheduling rules
- Incremental rebuild requires maintaining scheduler state across partial recompiles
- Race conditions in multi-threaded scheduling (deferred to single-threaded MVP)
- Signal assignment timing (active, inactive, NBA regions) must be correctly implemented

**MVP simplification:**
- Single-threaded scheduler eliminates concurrency complexity
- Restricted to synchronous logic + combinational assignments
- No UDP, no fork-join parallelism, no process-based delays in MVP

**Spike: REQUIRED.** Design and validate a minimal delta-cycle scheduler that handles:
1. always_ff onposedge(clk)
2. always_comb with signal assignments
3. $display and simulation time

Target: 2-week spike producing a working counter simulation.

---

### 2.5 Rust Cache Service (BUILD-CACHE-01)

**Feasibility: HIGH**

Standard distributed cache patterns (content-addressed storage, LRU eviction, concurrency via RwLock) are well-established in Rust. axum + serde + sled provides a complete stack.

**Known challenges:**
- Cache invalidation correctness is critical — incorrect invalidation causes silent simulation bugs
- Cross-process coordination via Unix socket requires proper locking
- Large artifact storage (compiled objects, serialized IR) needs size management

**No spike required.** Standard patterns apply. Include cache corruption detection and recovery in testing.

---

### 2.6 Python CLI Orchestrator

**Feasibility: HIGH**

Typer provides a clean CLI framework. Orchestration logic is primarily command composition and subprocess management.

**Known challenges:**
- Error propagation from child processes (C++ binary, Rust service) must be clear
- JSON logging format must be machine-parseable for CI integration
- Progress reporting during long compiles requires platform-agnostic terminal handling

**No spike required.** Straightforward integration task.

---

### 2.7 VCD Waveform Generator (WAVEGEN-01)

**Feasibility: HIGH**

VCD (Value Change Dump) format is a simple text format defined by IEEE 1364. A custom writer is ~500 lines of code.

**Known challenges:**
- VCD file sizes grow linearly with simulation duration and signal count
- Hierarchical signal naming must preserve source context
- FST support deferred to Q3 (requires external library evaluation)

**No spike required.** Well-understood format with clear specification.

---

### 2.8 Incremental Build System (BUILD-SVC-01)

**Feasibility: MEDIUM**

This is the **highest-risk subsystem**. Content-addressed caching with dependency tracking requires:
1. Accurate dependency graph construction from parsed AST
2. Hash computation over source files + compile options + included headers
3. Correct cache invalidation when any transitive dependency changes
4. Parallel job scheduling respecting dependency constraints

**Known challenges:**
- Header/include dependency tracking in SV is complex (include directives, package imports)
- Parameterized module instantiation creates implicit dependencies
- Cache hit/miss decisions directly affect user-perceived performance — wrong answers are worse than slow rebuilds

**Spike: CRITICAL.** Before architecture freeze, validate:
1. Dependency graph construction on a 10-module SV design
2. Cache invalidation correctness when modifying a leaf module
3. Incremental rebuild time vs. full rebuild time measurement

**Target spike timeline: 3 weeks.** This determines whether the primary value proposition (fast incremental builds) is achievable.

---

## 3. Team Skills Gap Analysis

| Skill Area | Current Assessment | Gap Size | Mitigation |
|-----------|-------------------|----------|------------|
| Slang/C++ binding | Unknown | Medium | Prototype spike in Week 1-2 |
| LLVM IR manipulation | Unknown | Medium | Tutorial + hello-world backend first |
| SV semantic modeling | High (assumed) | Low | Core competency area |
| Rust async/concurrent services | Unknown | Medium | Rust patterns well-documented |
| SystemVerilog testbench design | High (assumed) | Low | Core competency area |
| EDA toolchain orchestration | Unknown | High | Learning curve; plan for 2-3 week ramp |

**Recommendation:** Allocate Weeks 1-3 to proof-of-concept spikes on Slang integration and incremental build mechanics before beginning full implementation.

---

## 4. Risk Register

| ID | Risk | Impact | Likelihood | Mitigation |
|----|------|--------|------------|------------|
| R1 | Slang API breaking changes between versions | Medium | Low | Pin exact version; abstraction layer isolates changes |
| R2 | IR design unable to express target SV subset | High | Medium | Spike validates subset coverage before architecture freeze |
| R3 | LLVM build times exceed acceptable thresholds | Medium | Medium | Pre-built binaries via vcpkg; cache LLVM artifacts |
| R4 | Scheduler race conditions in multi-module designs | High | Medium | Single-threaded MVP; add threading in Q3 after correctness proven |
| R5 | Cache invalidation bugs cause silent incorrect simulations | Critical | Medium | Comprehensive regression suite; cache integrity checks |
| R6 | Team lacks LLVM/MLIR experience | High | Medium | Dedicated spike phase; external consultation if needed |
| R7 | Performance targets not met vs. Verilator | Medium | Medium | Benchmark-driven iteration; accept target relaxation if proven necessary |

---

## 5. Spike Recommendations

### Spike 1: Slang Parse Demo (Week 1)
**Goal:** Validate Slang API integration path
**Deliverable:** Minimal C++ program that parses a .sv file, prints module hierarchy and diagnostics
**Success criteria:** Parses 10-module design in <5 seconds; produces correct error messages

### Spike 2: Incremental Build Mechanics (Week 2-3)
**Goal:** Validate content-addressed cache + dependency graph approach
**Deliverable:** Prototype build service with hash-based cache on a toy SV design
**Success criteria:** Single-file change triggers <20% of total compile time for a 10-module design

### Spike 3: Delta-Cycle Scheduler (Week 3-4)
**Goal:** Validate event-driven runtime on restricted SV subset
**Deliverable:** Working simulation of a synchronous counter with waveform output
**Success criteria:** Correct timing behavior; waveforms match expected signal transitions

---

## 6. Conclusion

The proposed architecture is **technically feasible** for an MVP covering a practical SV subset. Two critical uncertainty areas require resolution before full implementation:
1. **IR expressiveness** — does the custom IR capture enough SV semantics?
2. **Incremental build performance** — can content-addressed caching deliver the promised speedup?

Both are addressable through focused spikes. If either spike fails, the architecture can be adjusted (e.g., switch to MLIR, simplify scope) without rework of completed components due to the modular design.

---

*Tagged: Finding (feasibility assessment)*
*Note: All risk assessments reflect current knowledge; will be refined after spike results.*
