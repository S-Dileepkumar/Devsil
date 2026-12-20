# DevSil Product Definition & Strategy

## Executive Summary

DevSil aims to build a high-performance, modular EDA platform focused on developer productivity through incremental compilation, transparent diagnostics, and modern toolchain practices. We will start with a focused MVP and expand toward a complete ecosystem.

---

## 1. Candidate Evaluation Matrix

### Option 1: RTL Analysis & Intelligent Design Exploration

| Criteria | Assessment |
|----------|------------|
| **Complexity** | Medium-High |
| **Open Integration** | Yosys (synthesis), pyAIDS (analysis) |
| **Internal Development** | ML-based design suggestions, pattern detection |
| **Team Effort** | 6-9 months for meaningful version |
| **Risks** | ML model accuracy, subjective "intelligent" value |
| **Licensing** | Yosys BSD, custom code MIT |
| **Unique Advantage** | AI-assisted RTL debugging/exploration |
| **MVP Feasibility** | Moderate - requires data pipeline |

### Option 2: Integrated Simulation & Verification Environment

| Criteria | Assessment |
|----------|------------|
| **Complexity** | High |
| **Open Integration** | Verilator, cocotb, PyUVM |
| **Internal Development** | Event scheduler, waveform engine, verification coordinator |
| **Team Effort** | 9-12 months for competitive version |
| **Risks** | Performance race with commercial tools, UVM compliance |
| **Licensing** | Verilator GPL, cocotb LGPL, potential conflicts |
| **Unique Advantage** | Modern debugging UX, better error messages |
| **MVP Feasibility** | Challenging - simulation kernels are complex |

### Option 3: SoC Architecture & IP Integration

| Criteria | Assessment |
|----------|------------|
| **Complexity** | Very High |
| **Open Integration** | CVA6, PULP platforms, OpenHW |
| **Internal Development** | IP integration framework, connectivity validation |
| **Team Effort** | 12-18 months |
| **Risks** | Market saturation, integration complexity |
| **Licensing** | Mixed (Apache, BSD, GPL across IPs) |
| **Unique Advantage** | Developer-friendly IP composition |
| **MVP Feasibility** | Low - requires extensive IP ecosystems |

### Option 4: Unified RTL-to-Simulation Workbench ⭐ RECOMMENDED

| Criteria | Assessment |
|----------|------------|
| **Complexity** | High but focused |
| **Open Integration** | Slang (frontend), Verilator/CIRCT (backend), Cocotb (verification) |
| **Internal Development** | Build system, cache layer, dependency tracking, CLI orchestration |
| **Team Effort** | 6-9 months for strong MVP |
| **Risks** | Managing multiple external dependencies |
| **Licensing** | MIT/Slang Apache, Verilator GPL-compatible modes |
| **Unique Advantage** | Fast iteration, incremental builds, unified workflow |
| **MVP Feasibility** | High - can leverage existing engines |

### Option 5: Full RTL-to-GDS Ecosystem

| Criteria | Assessment |
|----------|------------|
| **Complexity** | Extreme |
| **Open Integration** | OpenLane, Yosys, TritonLS, Magic, KLayout |
| **Internal Development** | Complete place-and-route, DRC/LVS, physical verification |
| **Team Effort** | 24+ months minimum |
| **Risks** | Massive scope, requires domain expertise |
| **Licensing** | Complex (GPL, proprietary flows) |
| **Unique Advantage** | End-to-end flow |
| **MVP Feasibility** | Very Low - too broad for small team |

---

## 2. Recommended Starting Product

### Vision Statement

DevSil is a high-performance EDA workbench that provides:
- **Blazing fast RTL compilation** with incremental rebuilds
- **Transparent diagnostics** with source-level debugging
- **Unified workflow** from code to simulation
- **Developer-centric design** prioritizing feedback loops

### Target Users

1. **Fabless ASIC/FPGA Design Teams** - Need fast iteration cycles
2. **Academic Research Groups** - Require accessible, extensible tools
3. **Open Source Hardware Projects** - Want community-driven development
4. **Individual Engineers** - Prefer lightweight, transparent toolchains

### Problem Statement

Current EDA workflows suffer from:
- Slow compile times (minutes to hours)
- Opaque error messages
- Fragmented toolchains requiring manual glue
- Proprietary lock-in and expensive licenses
- Poor incremental build support

---

## 3. Competitive Positioning

| Dimension | Commercial Tools | Our Approach |
|-----------|------------------|--------------|
| **Cost** | $10K-$100K+/year | Free/Open Core |
| **Speed** | Optimized but monolithic | Incremental + parallel |
| **Transparency** | Black box | Open IR, visible passes |
| **Extensibility** | Limited APIs | Plugin architecture |
| **Debug Experience** | Variable | Source-first, rich diagnostics |
| **Platform** | Windows/Linux/macOS | Linux-first, cloud-ready |

**Unique Value Proposition:** "The fastest path from RTL change to simulation result with human-readable diagnostics."

---

## 4. Proposed System Architecture

```
┌─────────────────────────────────────────────────────────────┐
│                    DevSil CLI Orchestrator                   │
│                 (Python/Rust Build Service)                  │
├──────────┬──────────┬──────────┬──────────┬────────────────┤
│ Frontend │   IR     │ Compiler │ Runtime  │   Verification │
│  (Slang) │ (MLIR/   │ (LLVM/   │ (C++     │   (Cocotb/     │
│          │  Custom) │ Custom)  │  Engine) │    Python)     │
├──────────┴──────────┴──────────┴──────────┴────────────────┤
│                    Cache & Dependency Layer                   │
│              (Content-addressed, version-aware)              │
├─────────────────────────────────────────────────────────────┤
│                    Waveform & Debug                         │
│                   (VCD/FST, GSOC)                           │
└─────────────────────────────────────────────────────────────┘
```

### Module Responsibilities

| Module | Language | Responsibility | External Dependencies |
|--------|----------|----------------|----------------------|
| CLI/Orchestrator | Python | Command routing, project management | Click/Typer |
| Frontend Adapter | C++ | Slang integration, SV parsing | Slang (Apache 2) |
| IR Layer | C++ | Internal representation, transformations | MLIR or custom |
| Compiler Backend | C++ | Code generation, optimization | LLVM (Apache 2) |
| Runtime Engine | C++ | Event scheduling, simulation | None (own code) |
| Cache Service | Rust | Content-addressed storage, invalidation | Rust standard lib |
| Build System | CMake/Ninja | Compilation orchestration | Existing tools |
| Waveform Generator | C++ | VCD/FST output | None (own code) |
| Test Framework | Python | Regression, benchmarking | pytest, cocotb |

---

## 5. Initial Technology Stack

| Component | Choice | Rationale | License |
|-----------|--------|-----------|---------|
| **Build System** | CMake + Ninja | Industry standard, parallel builds | BSD |
| **Frontend** | Slang | Fast SV parser, active development | Apache 2.0 |
| **IR/Compiler** | LLVM + MLIR | Proven compiler infrastructure | Apache 2 w/ LLVM exception |
| **Runtime** | C++20 | Performance-critical event loop | MIT |
| **Cache Service** | Rust | Memory safety, concurrent access | MIT/Apache |
| **CLI** | Python + Typer | Rapid prototyping, ecosystem | PSF |
| **Verification** | Cocotb + pytest | Python-native, mature | BSD |
| **Waveforms** | VCD first, FST later | Standard format, wide support | GPL-compatible |
| **Package Mgr** | Conan/CMake fetch | Dependency management | MIT |

---

## 6. MVP Feature List (Month 1-6)

### Phase 1: Core Pipeline (Months 1-2)
- [ ] Slang frontend integration
- [ ] Basic module instantiation and port mapping
- [ ] Simple event-driven simulator
- [ ] VCD waveform output
- [ ] Mod-12 counter example end-to-end

### Phase 2: Build System (Months 3-4)
- [ ] Content-addressed cache service
- [ ] Dependency graph construction
- [ ] Incremental compilation
- [ ] Parallel compilation of independent modules
- [ ] Quick mode vs performance mode

### Phase 3: Verification Workflow (Months 5-6)
- [ ] Python test harness
- [ ] Assertion checking
- [ ] Basic regression suite
- [ ] Benchmark comparison (vs Verilator)
- [ ] ALU example with testbench

---

## 7. 12-Month Roadmap

| Quarter | Theme | Key Deliverables |
|---------|-------|------------------|
| **Q1** | Foundation | Working compilation pipeline, basic simulator, cache layer |
| **Q2** | Performance | Incremental builds, parallel compilation, optimization passes |
| **Q3** | Verification | Test framework, assertion coverage, waveform viewer |
| **Q4** | Ecosystem | Plugin system, documentation, benchmark suite, community tools |

### Milestone Acceptance Criteria

| Milestone | Measurable Criteria |
|-----------|---------------------|
| M1: First Compile | Counter synthesizes, simulates, produces VCD in <1s |
| M2: Cache Works | Second compile 10x faster than first (cache hit) |
| M3: Incremental | Single file change triggers <10% rebuild time |
| M4: Benchmarks | 1.5x faster than Verilator on ALU benchmark |
| M5: Verification | 100 test cases passing with coverage report |
| M6: Production Ready | Documentation complete, API stable, GitHub releases |

---

## 8. Technical Risk Register

| Risk | Likelihood | Impact | Mitigation |
|------|------------|--------|------------|
| Slang API instability | Medium | High | Pin versions, abstract interface |
| LLVM version compatibility | Medium | Medium | Containerized builds, CI matrix |
| RTL performance gap | High | High | Focus on incremental, not full redesign |
| Memory usage in cache | Medium | Medium | Limit cache size, implement eviction |
| Concurrent modification bugs | Medium | High | Extensive testing, memory sanitizers |
| GPL licensing conflicts | Low | Critical | Use Verilator in compatible mode, avoid linking |
| Team knowledge gaps | High | Medium | Pair programming, documentation sprints |

---

## 9. Engineering Milestones

### Milestone 1: Repository Setup & Toolchain (Week 1-2)
- [ ] Git repository initialized with this structure
- [ ] CMakeLists.txt scaffolding created
- [ ] CI/CD pipeline configured
- [ ] Development environment documented

### Milestone 2: Frontend Integration (Week 3-6)
- [ ] Slang library linked and tested
- [ ] Parser wrapper implemented
- [ ] Basic module hierarchy extraction
- [ ] Unit tests for parser adapter

### Milestone 3: Minimal Simulator (Week 7-10)
- [ ] Event queue implementation
- [ ] Signal assignment semantics
- [ ] Delta cycle handling
- [ ] VCD writer
- [ ] Counter simulation test passing

### Milestone 4: Build Service (Week 11-14)
- [ ] Dependency graph builder
- [ ] Content-addressed cache
- [ ] Parallel job scheduler
- [ ] Incremental rebuild logic

### Milestone 5: Verification Framework (Week 15-18)
- [ ] Python test runner integration
- [ ] Assertion macros
- [ ] Coverage reporting
- [ ] Regression test suite

### Milestone 6: Documentation & Release (Week 19-22)
- [ ] User guide
- [ ] API reference
- [ ] Tutorial examples
- [ ] v0.1.0 release package

---

## 10. Success Metrics

| Metric | Target | Measurement |
|--------|--------|-------------|
| Compile time (incremental) | <10% of full compile | Benchmark logs |
| Simulation speed | ≥1x Verilator baseline | Cycle-count comparison |
| Memory usage | ≤2x Verilator peak | heaptrack profiling |
| Test pass rate | 100% on examples | CI reports |
| Developer satisfaction | >4/5 rating | Survey post-milestone |

---

*This document serves as the authoritative product definition. Any changes must be reviewed by the engineering organization and approved by the Founder.*

**Document Version:** 1.0  
**Last Updated:** 2026-11-26  
**Status:** PENDING FOUNDER APPROVAL
