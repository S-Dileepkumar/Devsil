# ADR-005: Plugin Architecture Strategy

**Status:** Proposed  
**Date:** 2026-11-26  
**Deciders:** Founder  
**Supersedes:** None

---

## Context

The architecture plan allows future extensibility — different frontends, backends, waveform formats, and verification frameworks may plug into the system. However, MVP scope is intentionally narrow. The question is how much plugin scaffolding to invest in now versus deferring.

## Decision

Adopt a **trait/interface-based plugin model** for the four extension points, but implement only the default plugins at MVP:

| Extension Point | Interface Trait (C++) | Default Implementation | Future Extensibility |
|-----------------|-----------------------|------------------------|---------------------|
| HDL Frontend | `IFrontendAdapter` | `slang_impl` | Other parsers (e.g., MyHDL) |
| Compiler Backend | `IBackendEmitter` | `llvm_impl` | Alternative optimisers |
| Simulation Engine | `ISimulationEngine` | `delta_cycle_runtime` | JIT-based runtime |
| Waveform Writer | `IWaveformWriter` | `vcd_writer` | FST writer (Q3) |

Interface contracts defined in `docs/architecture/component_architecture.md` §4. Each interface is a pure virtual C++ class with a single factory function returning the default:

```cpp
// component_architecture.md §4.2 excerpt
class IFrontendAdapter {
public:
    virtual ~IFrontendAdapter() = default;
    virtual CompilationResult compile(...) = 0;
    virtual std::unique_ptr<ModuleGraph> elaborate(...) = 0;
};

std::unique_ptr<IFrontendAdapter> create_slang_adapter();
```

No dynamic-loading plugin mechanism (dlopen) is implemented at MVP. Swapping extensions requires recompilation with the alternative implementation linked in.

## Consequences

**Benefits:**
- Clean dependency inversion: components depend on interfaces, not concrete types
- Swap-out paths exist without refactoring call sites
- Zero runtime cost — virtual dispatch is the only overhead; no reflection or registry lookup
- MVP code remains monolithic; no premature abstractions
- Testability: mock interfaces in unit tests

**Costs/Risks:**
- No runtime plugin discovery — adding a new backend requires rebuilding the entire binary
- Virtual dispatch overhead negligible (< 1%) but measurable in tight delta-cycle loops if interfaces used inside the scheduler inner loop
- Interface evolution requires coordinating changes across all implementations

**Mitigations:**
- Scheduler inner loop uses concrete `DeltaCycleRuntime` directly, not through interface, eliminating virtual dispatch overhead in the hot path
- Interfaces used only at stage boundaries (frontend → IR, IR → backend, runtime → wavegen)
- Registry pattern deferred until a second implementation is actually needed

## Alternatives Considered

| Alternative | Rejected Because |
|-------------|-----------------|
| Full dlopen plugin system | Over-engineering for MVP; adds security audit surface (NFR-SEC-001 constraint) |
| Configuration-driven selection (no traits) | Harder to test; coupling between config and implementation |
| Compile-time template specialisation | C++ template metaprogramming complexity; harder to swap at runtime even if desired later |
| Rust trait objects via FFI bridge | Adds cross-language dynamic dispatch complexity without benefit |

---

*Status: PROPOSED — Awaiting Founder approval.*
