# ADR-007: Testing Strategy

**Status:** Proposed  
**Date:** 2026-11-26  
**Deciders:** Founder  
**Superset:** None

---

## Context

Correctness in an RTL simulator is paramount — a wrong simulation result is worse than no result. Testing must cover: parser correctness against known SV subsets, IR round-trip fidelity, delta-cycle scheduling semantics, cache consistency, CLI surface, and end-to-end simulation benchmarks. The strategy must respect the GPLv2 boundary (Verilator never linked) and the "no fake validation" constraint from the mission brief.

## Decision

Three-tier testing strategy:

### Tier 1 — Unit Tests (C++ GTest + Rust cargo test + Python pytest)
- **Scope:** Individual functions, classes, data structures
- **C++**: GoogleTest, linked against `src/core/tests/CMakeLists.txt`
- **Rust**: `cargo test` in `src/cache_svc/`
- **Python**: `pytest` in `tests/unit/` for CLI logic and config parsing
- **Coverage target:** 80% minimum for core modules; 90% for cache service

### Tier 2 — Integration Tests (SV specimen compilation + sim regression)
- **Scope:** Cross-component flows that exercise real hardware
- **Specimen designs** live in `tests/specimens/`:
  - `adder.sv` — basic combinational + sequential adder
  - `ff_counter.sv` — flip-flop counter verifying clock-edge behaviour
  - `srlatch.sv` — SR latch verifying NBA region ordering
  - `ring_osc_guard.sv` — ring oscillator verifying infinite-loop guard
  - `dual_port_ram.sv` — benchmark circuit for perf measurements
  - `alu.sv` — ALU benchmark for CI timing gate
- Each specimen has a companion `.golden.vcd` expected waveform
- Test invokes full compile→sim pipeline and diff VCD against golden

### Tier 3 — Performance / Benchmarks
- **Scope:** NFR compliance measurement
- **Benchmarks** run via `tests/benchmarks/run.sh`:
  - Startup latency (NFR-PERF-001): `time devsil --help` × 5
  - Memory ceiling (NFR-PERF-002): RSS measurement during ALU compile
  - Incremental rebuild (NFR-PERF-003): edit-and-rebuild ratio
  - Parallel scaling (NFR-PERF-004): N-module speedup curve
  - CI duration (NFR-PERF-006): full regression wall-clock
- Results stored in `artifacts/benchmark-results/` as JSON reports

### Non-Testing Constraints
- No fabricated test results or benchmark numbers — only measured values recorded
- Verilator used only in Tier 2 specimens for golden VCD generation (via `--compat verilator` mode in controlled test context), never linked into DevSil itself
- UVM/SystemVerilog claims explicitly avoided — tests verify only the documented SV subset

## Consequences

**Benefits:**
- Gold VCD comparison catches scheduling bugs early
- Specimen-based tests are human-verifiable (designers can inspect the VCD visually)
- Benchmark suite enforces NFR commitments objectively
- Clear separation between correctness tests (must pass) and performance tests (measured, not gated)

**Costs/Risks:**
- Maintaining golden VCD files grows with specimen count
-benchmarks sensitive to hardware variance; CI must run on consistent runners
- Ring oscillator guard tests require careful design to ensure the guard triggers reliably

**Mitigations:**
- Golden VCDs stored as compressed references; regenerated via `scripts/regen-golden.py` when scheduling rules change
- Benchmark CI jobs pinned to specific GitHub Actions runner types
- `MAX_DELTA_CYCLES` constant set conservatively (1 M) so guards fire well before wall-clock exhaustion

## Alternatives Considered

| Alternative | Rejected Because |
|-------------|-----------------|
| Property-based testing (QuickCheck-style) | Adds dependency; gold-VCD approach is more aligned with RTL engineering practice |
| Formal verification of scheduler | Correct but out of scope for MVP; delta-cycle semantics tested operationally instead |
| Coverage-guided fuzzing of parser | Promising but requires significant infrastructure investment post-MVP |

---

*Status: PROPOSED — Awaiting Founder approval.*
