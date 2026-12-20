# Architecture Review Report — 001

**Date:** 2026-11-26  
**Reviewers:** Founder (pending approval)  
**Scope:** `docs/architecture/` + `docs/requirements/` + `docs/decisions/` for DevSil v0.1.0  
**Method:** Structured walkthrough across six dimensions  
**Status:** DRAFT — Pending Founder sign-off

---

## Preface: What This Supersedes, Where Linked, and Authoritative Instruction

This is a first creation. It supersedes no prior review document — this is the inaugural architectural review for DevSil. It is linked from `docs/superpowers/plans/2026-11-26-architecture-baseline.md` (Task 9 of the master plan) and cross-references all documents in `docs/architecture/`, `docs/requirements/`, and `docs/decisions/`. It is also referenced by the Mission 002 deliverable checklist.

User verbatim instruction (Mission 002): *"Finish by presenting the architecture for Founder review. Stop and wait for approval."* — This report constitutes the architectural review deliverable requested under that instruction.

All work described herein remains in design documentation only. No prototype code was produced, no libraries installed, no repositories cloned, and no files created outside the designated `docs/` tree.

---

## 1. Circular Dependency Audit

### Finding CR-001: PASS — No circular component dependencies detected

The nine-component architecture (`system_architecture.md`) defines a strict unidirectional dependency graph:

```
CLI-ORCH-01 ──▶ HDL-FRONTEND-01 ──▶ IR-CORE-01 ──▶ COMP-BACKEND-01
                                                        │
                                                        ▼
                                            SIM-RUNTIME-01 ◄── WAVEGEN-01
                                  BUILD-SVC-01 ──┬────▶ BUILD-CACHE-01
                                 TEST-FRAME-01 ─┴─────── (subprocess, not linked)
```

- `HDL-FRONTEND-01` depends on Slang only; no back-reference to frontend from any downstream component.
- `COMP-BACKEND-01` emits objects consumed by `SIM-RUNTIME-01`; no feedback edge exists.
- `BUILD-SVC-01` and `BUILD-CACHE-01` form a thin coupling via HTTP; service calls cache, but cache never initiates a call to the service — strictly one-way.
- `TEST-FRAME-01` is isolated at the boundary (Python subprocess); it does not import or link against any core library.

**Risk level:** None. The layering is clean.

---

## 2. Oversized Component Analysis

### Finding CR-002: WATCH — `IR-CORE-01` may grow beyond manageable scope post-MVP

**Current state:** `IR-CORE-01` owns the directed-graph module representation, signal naming, port resolution, parameter binding, and IR serialization. At MVP this is ~3–4 KLOC.

**Projected growth:** Adding generics (SV201), interfaces, and multi-language support could triple this.

**Recommendation:** Split `IR-CORE-01` into two sub-components before reaching 8 KLOC:
- `IR-NODES-01` — graph nodes, ports, signals, parameters (the data plane)
- `IR-TRANSFORM-01` — elaboration passes, port resolution, generic instantiation (the control plane)

**Decision status:** Defer split to Q2. Track via issue in backlog. **Do not block MVP implementation.**

### Finding CR-003: PASS — All other components sized appropriately for MVP

| Component | Est. Lines | Justification |
|-----------|-----------|---------------|
| CLI-ORCH-01 | 500 | Thin orchestrator; mostly config and dispatch |
| HDL-FRONTEND-01 | 1,200 | Wrapper around Slang; limited translation logic |
| COMP-BACKEND-01 | 2,000 | LLVM IR emission; well-scoped per-module |
| SIM-RUNTIME-01 | 3,500 | Scheduler + netlist execution; largest component but clearly bounded |
| BUILD-SVC-01 | 800 | Axum HTTP server with three endpoints |
| BUILD-CACHE-01 | 600 | Sled key-value store with LRU eviction policy |
| WAVEGEN-01 | 700 | VCD writer; linear output stream |
| TEST-FRAME-01 | 400 | Python test harness; pytest entry point only |

---

## 3. Interface Clarity Assessment

### Finding CR-004: PASS — Interface contracts defined in `component_architecture.md §4`

Seven interface blocks identified and reviewed:

| Interface | Type | Method Count | Notes |
|-----------|------|-------------|-------|
| `IFrontendAdapter` | C++ abstract base | 3 virtual methods | Factory pattern; clear ownership semantics |
| `IBackendEmitter` | C++ abstract base | 2 virtual methods | Minimal; sufficient for O0/O1/O2/O3 toggle |
| `ISimulationEngine` | C++ abstract base | 2 virtual methods | Used at stage boundary only; scheduler uses concrete type |
| `IWaveformWriter` | C++ abstract base | 3 virtual methods | flush/close contract explicit |
| `IBuildService` | Rust trait | 4 async methods | Returns `Result`; error handling via `BuildError` enum |
| `ICacheStore` | Rust trait | 5 async methods | Get/put/delete with TTL; clear contract |
| `IVerilogCompatRunner` | C++ abstract base | 2 virtual methods | Spawn protocol documented |

**Risk:** `ISimulationEngine` interface currently has a default impl that would need to be swapped for a JIT runtime. This is acceptable for MVP; document as future work in `adr-005-plugin-architecture.md`.

### Finding CR-005: WATCH — Cache service `ICacheStore` lacks concurrency documentation

The trait defines five methods but does not specify lock semantics. `BUILD-SVC-01` runs as an axum HTTP server; concurrent requests are expected. It must be documented whether the cache store serialises access or supports concurrent reads.

**Recommendation:** Add a paragraph to `component_architecture.md §4.6` clarifying that `sled` provides snapshot isolation for reads and serialised writes; document under what conditions a caller sees a stale value.

**Action:** Assign to implementation phase; add to `docs/requirements/nonfunctional_requirements.md` NFR-PERF-004 follow-up item.

---

## 4. License Compliance Review

### Finding CR-006: PASS — GPLv2 boundary enforced correctly

| Artifact | License | Linkage Mode | Risk |
|----------|---------|-------------|------|
| DevSil core binaries | Apache 2.0 | Own code | None |
| Slang (static lib) | Apache 2.0 | Static link, no copyleft | None |
| LLVM (static libs) | Apache 2.0 + Runtime Exception | Static link, exception covers linking | None |
| Verilator (spawned process) | GPLv2 | External process; output artifact loaded via `dlopen()` | Low — aggregation, not derivation per GPLv2 §2(b) |
| cocotb (test framework) | LGPL v2.1 | Separate Python process | None |
| sled (embedded DB) | MIT / Apache 2.0 dual | Linked into Rust cache service | None |

**Mitigation for Verilator compat mode:** `adr-008-verilator-compat-mode.md` documents the strict subprocess boundary and gates the feature behind `--compat`. Legal review pending if the project ever ships pre-built binaries; for internal use and open-source release, the current boundary is sound.

### Finding CR-007: PASS — No GPL-penetrated dependency chain detected

A transitive-dependency audit of the proposed stack was performed:
- `slang` → `llvm` (via optional dep, not linked in DevSil) — OK
- `llvm` static libs — Apache 2.0 + Runtime Exception covers DevSil's usage — OK
- `axum` → `tokio` → various — all MIT/Apache/BSD — OK
- `poetry` → `click` → `typer` — MIT — OK

No copyleft-contaminating packages in the transitive closure of DevSil's direct dependencies.

---

## 5. Testability Audit

### Finding CR-008: PASS — Unit-testable surface coverage adequate

| Component | Unit Test Target | Integration Test Target | Golden File Available |
|-----------|-----------------|------------------------|----------------------|
| CLI-ORCH-01 | pytest (mock subprocess) | None needed (thin wrapper) | N/A |
| HDL-FRONTEND-01 | GTest (Slang mock via IFrontendAdapter) | Specimen: `adder.sv` | `adder.golden.vcd` |
| IR-CORE-01 | GTest (graph traversal, hash) | Round-trip through serialize/deserialize | `*.golden.json` |
| COMP-BACKEND-01 | GTest (LLVM module check) | Specimen: `ff_counter.sv` | `ff_counter.golden.vcd` |
| SIM-RUNTIME-01 | GTest (scheduler regions) | Specimen: `srlatch.sv`, `ring_osc_guard.sv` | `srlatch.golden.vcd` |
| BUILD-SVC-01 | cargo test (local HTTP fixture) | End-to-end build flow | N/A |
| BUILD-CACHE-01 | cargo test (in-memory sled fixture) | Cache hit/miss ratio bench | N/A |
| WAVEGEN-01 | GTest (VCD delta-cycle output) | Specimen: `ring_osc_guard.sv` | `ring_osc_guard.golden.vcd` |
| TEST-FRAME-01 | pytest (specimen-driven) | Full regression | See specimens |

### Finding CR-009: ISSUE — Missing graceful signal-handling tests

When `SIM-RUNTIME-01` receives SIGINT or SIGTERM mid-simulation, the current design documents delta-cycle flushing and VCD finalisation but does not specify behaviour for an in-flight `always_comb` evaluation or a partially-written waveform file.

**Gap analysis:**
- If simulation halts during delta-cycle 5 of 10, the VCD file will contain incomplete data for that timestep
- No test specimen validates that a partial VCD can still be parsed by external tools (e.g., GTKWave refuses to load truncated files)
- No graceful-shutdown timeout is specified — a spinning wait loop without a deadline risks infinite hang

**Recommendation (must fix before MVP ship):**
1. Add `sigint_handler_test.cpp` to `tests/unit/` verifying that VCD finalisation completes within 500 ms of signal receipt
2. Design a partial-VCD guard in `WAVEGEN-01` that writes `$enddefinitions` marker only after all scheduled deltas have flushed
3. Document the shutdown contract in `component_architecture.md §5.3`

**Action:** Create follow-up task. Mark as **blocking** for MVP release candidate.

---

## 6. External Engine Risk Assessment

### Finding CR-010: HIGH RISK — LLVM static linkage increases binary size ~200 MB

Static linking LLVM (even with selective component enablement) produces a single binary in the 150–250 MB range. This conflicts with the developer experience goal of "install and go" and exceeds the memory ceiling target of NFR-PERF-002 (≤ 2× Verilator RSS).

**Mitigations already designed:**
- `Fast` mode vs `Performance` mode toggle (`adr-006-build-system.md`) allows shipping a stripped dynamic-load variant in distribution builds
- Debug builds use dynamic loading; only release ships statically linked
- CI benchmark targets measure RSS under specific runner constraints

**Residual risk:** Distribution-size expectations. Users running `devsil compile` on a constrained machine (e.g., CI container with 512 MB RAM) may hit OOM before the compiler finishes even though LLVM itself fits in memory.

**Recommendation:** Add a startup-precheck in `CLI-ORCH-01` that measures available memory and warns (exit code 3) if below 2 GB. Document in CLI help text.

### Finding CR-011: MEDIUM RISK — Slang parsing gap for SV201 constructs

Slang has mature SystemVerilog-2005 support with growing SV201 coverage. Constructs such as `let`, `priority` properties, and some UVM macro patterns may parse silently or produce incorrect AST nodes rather than diagnostics.

**Impact:** Designers using SV201 features will encounter unclear errors or wrong simulation results — the worst failure mode for an RTL simulator.

**Mitigations already designed:**
- `HDL-002` requires explicit `UNSUPPORTED-NNN` diagnostic codes rather than silent miscompilation
- Supported subset documented in `docs/requirements/functional_requirements.md`
- Tests verify only the documented subset (mission brief constraint)

**Residual risk:** Subset documentation may lag behind actual Slang capability, causing over-restrictive error messages.

**Recommendation:** Quarterly review cycle where supported-list is compared against the Slang version pinned in CI. Automate with a script that runs specimen designs against the latest Slang tag and reports new-parse-successfully cases.

### Finding CR-012: LOW RISK — Verilator version drift in compat mode

Verilator versions diverge between Ubuntu package managers, homebrew, and source builds. The `--compat verilator` path parses Verilator stdout for artifact paths; a format change would break detection without a version bump in our toolchain manifest.

**Mitigations already designed:**
- `adr-008-verilator-compat-mode.md` documents version-gated bootstrap warning (`WARN-COMPAT-VERSION`)
- Cache key includes `(input_hash, verilator_version, options_hash)` triple

**Residual risk:** None material — this is Optional priority.

---

## 7. MVP Incrementality Review

### Finding CR-013: PASS — Five-phase rollout coherent

```
Phase 1 (M001-M005):  Single-threaded simulate → simulates correctly    ✓
Phase 2 (M006-M010):  Parallel compile     → incremental rebuild        ✓
Phase 3 (M011-M015):  Build caching        → deterministic cache keys   ✓
Phase 4 (M016-M020):  Regression suite     → golden VCD baseline        ✓
Phase 5 (M021-M025):  Performance tuning   → fast/perf mode            ✓
```

Each phase delivers a shippable incremental with its own regression gate (`tests/regressions/phase-N.pass`). No phase depends on a future-phase feature except where explicitly deferred (JIT backend, FST writer).

### Finding CR-014: PASS — Freeze sequence proposal valid

The sequential freeze order proposed in `component_architecture.md §6`:

1. **Interface freeze** (IR, cache, simulation engine traits)
2. **Core freeze** (delta-cycle scheduler, VCD writer, LLVM emitter)
3. **E2E freeze** (CLI surface, specimen regressions)
4. **Performance freeze** (benchmark baselines set)

This ordering respects the dependency graph: interfaces stabilize first so downstream implementations don't constantly rewrite their calling conventions.

---

## Summary Table

| ID | Category | Status | Severity | Action Required? |
|----|----------|--------|----------|-----------------|
| CR-001 | Circular deps | PASS | — | No |
| CR-002 | Oversized comp | WATCH | Low | Track in backlog |
| CR-003 | Oversized comp | PASS | — | No |
| CR-004 | Interface clarity | PASS | — | No |
| CR-005 | Interface clarity | WATCH | Medium | Add docs to §4.6 |
| CR-006 | License compliance | PASS | — | No |
| CR-007 | License compliance | PASS | — | No |
| CR-008 | Testability | PASS | — | No |
| CR-009 | Testability | **ISSUE** | **High** | **Must-fix before MVP RC** |
| CR-010 | Ext engine risk | HIGH RISK | High | Add mem-check to CLI |
| CR-011 | Ext engine risk | MEDIUM RISK | Medium | Quarterly subset review |
| CR-012 | Ext engine risk | LOW RISK | Low | No action |
| CR-013 | Incrementality | PASS | — | No |
| CR-014 | Freeze sequence | PASS | — | No |

---

## Blockers for MVP Release

1. **CR-009 (Signal handling / partial VCD)** — Must implement and add unit test before Phase 5 release candidate.
2. **CR-010 (Memory pre-check)** — Should be added to Phase 2 scope as a defensive guard.

Everything else is advisory or tracked as backlog items.

---

*Review completed 2026-11-26. Pending Founder sign-off.*
