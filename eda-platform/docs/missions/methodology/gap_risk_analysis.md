# Gap & Risk Analysis — DevSil UVM/SV Integration

## 1.1 IEEE Compliance Gaps

### Critical Gaps (Must-Fix Before MVP)
| Gap | Impact | Reference |
|-----|--------|-----------|
| **2-state vs 4-state types** | `logic` (2-state) vs `reg` (4-state) semantics affect simulation correctness. DevSil currently treats all signals as 2-state unsigned. | IEEE 1800-2017 §6.4, §13.4 |
| **Scheduling regions** | Only Active/NBA implemented. Missing: Preponed, Inactive, Re-NBA, Observed, Postponed, Pre-Postponed. Causes simulation mismatches in testbenches with timing checks. | IEEE 1800-2017 §6.6 |
| **Clocking blocks** | AXI UVM testbenches use clocking blocks for edge-sensitive verification. Not supported — signals bypass clocking discipline. | IEEE 1800-2017 §13.9 |
| **Assertions** | `assert/cover` blocks in AXI interfaces (`axi_if.sv` has 22 assert/cover properties) not evaluated. Silent misbehavior risk. | IEEE 1800-2017 §14 |
| **Virtual interfaces** | UVM virtual interface pointers not resolved. DevSil's `axi_if` has no virtual interface support. | IEEE 1800-2017 §7.4 |
| **4-state X/Z propagation** | Signals resolve to 0/1 only. X/Z bugs silent in large designs. | IEEE 1800-2017 §13.5 |

### High-Impact Scalability Bottlenecks
| Bottleneck | Current State | Risk |
|------------|---------------|------|
| **Name/symbol lookup** | Linear scan through flat symbol table | Quadratic in hierarchical designs → 100K+ line designs degenerate to O(n²) |
| **Parameter elaboration** | Full re-elaboration when `param` changes | No incremental support → full recompilation bottleneck |
| **Hierarchy flattening** | Done once at parse; no re-flatten for edits | Edit-forces full reparse |
| **Dependency DAG** | Rebuilt on every `make` | T-008 smart rebuilds partially address but not SV-parameter-aware |
| **Scheduling graph** | Simple min-heap event queue | No support for multi-region scheduling → incorrect NBA ordering |

### Medium-Impact Missing Features
- **Packages/package visibility** — `import`/`export` not enforced; all symbols globally visible
- **Modport semantics** — Interfaces have modports but DevSil ignores directional filtering
- **Program blocks** — `program`/`modport` not parsed; UVM testbenches use `program` blocks
- **Assistant/clocking block skew** — No delta-cycle skew support within clocking blocks
- **UDPI/O** — `interface` ports not connected to DUT ports systematically
- **Dynamic arrays** within structs — Not tracked in SignalValue struct

## 1.2 Large-Scale Feasibility Risks

| Risk | Probability | Mitigation |
|------|-------------|------------|
| **Elaboration explosion** — `generate` loops, `foreach` with millions of instances | High | Deferred generate expansion; lazy instance instantiation; cache by generate template |
| **AST/IR bloat** — 4-state types, full string tracking, deep hierarchy | Medium | 2-state default; optional 4-state mode; streamed IR emission |
| **Quadratic name lookup** — Hierarchical `full_name()` calls | High | Flat symbol table with `/`-path indexing; hash-based resolution; avoid recursive full_name() |
| **Scheduling race conditions** — NBA ordering across hierarchy levels | Medium | Per-procedure event queues; merge at delta-cycle boundary; test with AXI testbench |
| **Memory peak during coverage DB writes** — SQLite WAL growth | Medium | LRU eviction (INF-005, 4GiB cap); batched writes at end-of-run only |
| **Non-deterministic multi-seed regression** — Random seed handling | Low (already some support) | Seed tracking per-run; reproducible cache keys; --seed flag exists |

## 1.3 Gap Prioritization Matrix

| Priority | Area | Effort | Impact | Dependencies |
|----------|------|--------|--------|--------------|
| P0 | Scheduling regions (NBA/Active only) | Medium | Critical for UVM timing | Frontend IR extension |
| P0 | 2-state vs 4-state typing | Medium | Critical for X/Z bugs | SignalValue struct redesign |
| P1 | UVM factory/config_db/TLM | High | High for verification integration | New module: `uvm/`
| P1 | Virtual interfaces | High | High for UVM connection | Interface redesign |
| P2 | Assertion evaluation | Medium | Medium (diagnostics only) | Scheduling + IR |
| P2 | Package/modport support | Medium | Medium | Interface + hierarchy |
| P3 | Quadratic algorithm elimination | High | High (scale) | Symbol table redesign |
| P3 | Incremental compile for params | High | High (workflow) | Cache system (T-008) |

---