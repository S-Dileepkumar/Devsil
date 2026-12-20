# Open-Source Engine Evaluation Matrix

> **Document purpose:** Evaluate candidate open-source engines against DevSil's technical requirements to justify engine selection decisions.
> **Status:** Finding (engine capability assessment)
> **Related:** `product-definition.md` Section 2 (Technology Stack), `eda_landscape.md`

---

## 1. Evaluation Criteria

| Criterion | Weight | Description |
|-----------|--------|-------------|
| **Feature Coverage** | 30% | Ability to parse/compile/simulate the target SV subset |
| **Performance** | 25% | Compilation speed, simulation speed relative to Verilator baseline |
| **License Compatibility** | 20% | Permissiveness for embedding in proprietary/MIT product |
| **API Maturity** | 15% | Quality of programmatic interface for integration |
| **Active Maintenance** | 10% | Commit frequency, issue resolution, community health |

---

## 2. Frontend Engine Comparison

### Slang (MikePopoloski/slang)

| Criterion | Score | Evidence |
|-----------|-------|----------|
| Feature Coverage | 9/10 | Full SystemVerilog 2017 support; excellent error recovery |
| Performance | 8/10 | Designed for speed; fastest known SV parser |
| License Compatibility | 9/10 | Apache 2.0 — fully permissive |
| API Maturity | 8/10 | Well-documented C++ API; active issue tracking |
| Active Maintenance | 9/10 | Frequent releases; strong contributor base |
| **Weighted Total** | **8.6/10** | **RECOMMENDED** |

**Decision:** Select Slang 2.x stable as primary frontend. Pin version; abstract via HDL-FRONTEND-01 adapter layer.

---

### Yosys (YosysHQ/yosys)

| Criterion | Score | Evidence |
|-----------|-------|----------|
| Feature Coverage | 7/10 | Good Verilog/SV parsing; synthesis-focused, not simulation |
| Performance | 7/10 | Fast for synthesis; irrelevant for our use case |
| License Compatibility | 9/10 | BSD 2-clause |
| API Maturity | 6/10 | C++ API exists but less polished than Slang |
| Active Maintenance | 8/10 | Active; strong community |
| **Weighted Total** | **7.2/10** | **DEFERRED — consider for analysis-only features** |

**Decision:** Do not use as primary frontend. May be used externally (subprocess) for linting/static analysis in Q3+.

---

### Icarus Verilog

| Criterion | Score | Evidence |
|-----------|-------|----------|
| Feature Coverage | 4/10 | Verilog-2001 only; limited SV support |
| Performance | 5/10 | Adequate but slow compared to Slang/Verilator |
| License Compatibility | 8/10 | GPL v3 |
| API Maturity | 5/10 | Procedural API; dated design |
| Active Maintenance | 4/10 | Infrequent releases; stagnating |
| **Weighted Total** | **5.0/10** | **REJECTED** |

**Decision:** Rejected due to insufficient SV coverage and stagnating maintenance.

---

### Custom Parser

| Criterion | Score | Evidence |
|-----------|-------|----------|
| Feature Coverage | TBD | Would need to implement full SV grammar |
| Performance | TBD | Likely slower initially; optimization possible later |
| License Compatibility | 10/10 | Fully own code |
| API Maturity | 2/10 | Must build from scratch |
| Active Maintenance | — | Unbounded effort |
| **Weighted Total** | **~4.0/10** | **REJECTED** |

**Decision:** Rejected. Building an SV parser is a multi-year effort with no strategic advantage over using Slang.

---

## 3. Backend / IR Comparison

### LLVM + MLIR (llvm-project)

| Criterion | Score | Evidence |
|-----------|-------|----------|
| Feature Coverage | 9/10 | MLIR provides extensible IR dialects; LLVM codegen is battle-tested |
| Performance | 9/10 | Industry-leading optimizer; JIT and AOT both supported |
| License Compatibility | 8/10 | Apache 2.0 + LLVM exception — permissive with attribution |
| API Maturity | 7/10 | Complex API; steep learning curve; well-documented |
| Active Maintenance | 9/10 | Extremely active; large contributor base |
| **Weighted Total** | **8.4/10** | **RECOMMENDED (with gating)** |

**Decision:** Select LLVM 17+ with custom lightweight IR for MVP. MLIR evaluation gated to Q2 with measured performance requirement. AOT native object compilation first; JIT deferred to post-MVP.

---

### GCC / Clang Direct Codegen

| Criterion | Score | Evidence |
|-----------|-------|----------|
| Feature Coverage | 6/10 | Can generate C++ from RTL; limited optimization control |
| Performance | 7/10 | Good but relies on clang optimization passes |
| License Compatibility | 8/10 | GPL v3 + runtime exception |
| API Maturity | 7/10 | libclang provides reasonable API |
| Active Maintenance | 8/10 | Very active |
| **Weighted Total** | **6.9/10** | **DEFERRED** |

**Decision:** Not selected. LLVM offers superior IR-level control needed for hardware-specific optimizations. May revisit if LLVM proves too heavy for MVP scope.

---

### Custom Code Generator

| Criterion | Score | Evidence |
|-----------|-------|----------|
| Feature Coverage | 3/10 | Must implement entire compiler backend |
| Performance | 4/10 | Initial impl unlikely to match optimized compilers |
| License Compatibility | 10/10 | Fully own |
| API Maturity | 2/10 | Entire infrastructure must be built |
| Active Maintenance | — | Unbounded |
| **Weighted Total** | **3.8/10** | **REJECTED** |

**Decision:** Rejected. Writing a production-quality code generator is a decades-long effort. Leverage LLVM.

---

## 4. Runtime Engine Comparison

### Custom C++ Event-Driven Simulator

| Criterion | Score | Evidence |
|-----------|-------|----------|
| Feature Coverage | 8/10 | Full control over delta-cycle semantics, scheduling |
| Performance | 8/10 | Can optimize for target workload; no abstraction overhead |
| License Compatibility | 10/10 | Fully own code |
| API Maturity | TBD | Must be designed from scratch |
| Active Maintenance | TBD | Ongoing development |
| **Weighted Total** | **8.0/10** | **RECOMMENDED** |

**Decision:** Build custom C++20 event-driven runtime. Control over scheduler is critical for simulation accuracy and incremental rebuild support. Scope to SV subset in MVP.

---

### Verilator Inline Integration

| Criterion | Score | Evidence |
|-----------|-------|----------|
| Feature Coverage | 8/10 | Excellent SV subset support |
| Performance | 9/10 | Industry best-in-class compile-to-C++ speed |
| License Compatibility | **2/10** | **GPLv2 — cannot link into MIT/Apache product** |
| API Maturity | 7/10 | Command-line oriented; library API limited |
| Active Maintenance | 9/10 | Very active; large user base |
| **Weighted Total** | **5.8/10** | **REJECTED FOR LINKING** |

**Decision:** **CRITICAL DECISION** — Verilator GPLv2 makes direct linking impossible for an MIT-licensed product. Verilator may run as an **external process only** via subprocess spawning. Documented separation boundary in COMP-BACKEND-01.

---

### ghdl (GHDL Project)

| Criterion | Score | Evidence |
|-----------|-------|----------|
| Feature Coverage | 3/10 | VHDL-focused; minimal SV support |
| Performance | 5/10 | Decent for VHDL; irrelevant for our stack |
| License Compatibility | 6/10 | GPL + runtime exception — some flexibility |
| API Maturity | 5/10 | CLI-oriented |
| Active Maintenance | 6/10 | Moderate activity |
| **Weighted Total** | **4.6/10** | **REJECTED** |

**Decision:** Rejected. VHDL focus does not align with SV-first product strategy.

---

## 5. Verification Framework Comparison

### cocotb + pytest

| Criterion | Score | Evidence |
|-----------|-------|----------|
| Feature Coverage | 7/10 | Python testbench access; assertion checking; coverage |
| Performance | 7/10 | Overhead from Python bridge; acceptable for MVP |
| License Compatibility | 9/10 | LGPL (cocotb) + MIT (pytest) — clear boundaries |
| API Maturity | 8/10 | Well-documented; large community |
| Active Maintenance | 8/10 | Very active; backed by multiple organizations |
| **Weighted Total** | **7.6/10** | **RECOMMENDED** |

**Decision:** Select cocotb + pytest as verification framework. Clean separation boundary between LGPL testbench code and MIT core engine.

---

### PyUVM

| Criterion | Score | Evidence |
|-----------|-------|----------|
| Feature Coverage | 9/10 | Complete UVM 1.2d implementation in Python |
| Performance | 5/10 | Python interpretation overhead; not production-grade speed |
| License Compatibility | 8/10 | Apache 2.0 |
| API Maturity | 6/10 | Functional but less mature than cocotb |
| Active Maintenance | 6/10 | Moderate activity |
| **Weighted Total** | **6.6/10** | **DEFERRED to post-MVP** |

**Decision:** PyUVM is a strong candidate for Q2+ verification expansion but deferred for MVP. cocotb provides sufficient verification capability with lower complexity.

---

## 6. Summary Recommendation Table

| Layer | Selected | Alternative | Confidence |
|-------|----------|-------------|------------|
| **Frontend** | Slang 2.x (Apache 2.0) | Yosys (BSD, deferred) | High |
| **IR / Backend** | LLVM 17+ custom IR (Apache 2.0 + exception) | MLIR (gated Q2) | High |
| **Runtime** | Custom C++20 event-driven simulator | None — must be built | High |
| **Cache Service** | Rust 1.70+ (own impl, MIT) | None — must be built | High |
| **Verification** | cocotb + pytest (LGPL/MIT) | PyUVM (deferred) | High |
| **CLI Orchestration** | Python 3.11+ + Typer (MIT) | None — must be built | High |

### Excluded Engines (with rationale)

| Engine | Reason for Exclusion |
|--------|---------------------|
| Verilator (inline) | **GPLv2 incompatibility** — cannot link; usable only as external process |
| Icarus Verilog | Insufficient SV support; stagnating |
| ghdl | VHDL-focused; wrong language target |
| Custom parser | Multi-year effort; no strategic advantage |
| Custom code generator | Equivalent to reinventing LLVM; no advantage |
| PyUVM | UVM compliance is out-of-scope for MVP; defer to Q2+ |

---

*Tagged: Finding (engine evaluation matrix)*
*Note: All scores are expert assessment estimates; will be validated with benchmark measurements during Milestone 1 spike.*
