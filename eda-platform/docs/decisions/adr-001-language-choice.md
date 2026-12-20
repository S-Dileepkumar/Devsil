# ADR-001: Language Choice for Core Components

**Status:** Proposed  
**Date:** 2026-11-26  
**Deciders:** Founder  
**Supersedes:** None

---

## Context

DevSil must interoperate with three external engines (Slang C++ library, LLVM C++ API, Verilator external process) and serve a Python CLI front-end. The choice of implementation language(s) affects: compile-time performance, interop ergonomics, license compatibility, hiring pool, and runtime overhead.

Two broad approaches were considered:

1. **Single-language approach** — Rust or C++ for everything, with Python only at the CLI boundary.
2. **Multi-language approach** — C++ for the simulation/runtime and compilation pipeline, Rust for the cache service and build orchestration, Python for the CLI.

This document is part of the Mission 002 architecture baseline deliverables for DevSil. It supplements `docs/architecture/component_architecture.md` (§3 layers, §4 interfaces) and is cross-referenced by `docs/decisions/adr-003-engine-selection.md`, `docs/decisions/adr-005-plugin-architecture.md`, and `docs/requirements/traceability_matrix.md`. It supersedes no prior decisions — this is the first formal record of the language-choice decision for DevSil.

User verbatim instruction (Mission 002): *"All work must remain in design documentation only. Do not produce runnable prototype code, do not install any libraries, do not clone any repositories, and do not create files outside the designated docs/architecture/ tree."*

## Decision

Adopt a multi-language approach:

| Layer | Language | Rationale |
|-------|----------|-----------|
| HDL-FRONTEND-01 → IR-CORE-01 → COMP-BACKEND-01 → SIM-RUNTIME-01 | **C++20** | Direct linkage to Slang (C++ API), LLVM (C++ API); zero-copy IR representation; event-loop imperative style maps naturally to delta-cycle scheduler |
| BUILD-SVC-01, BUILD-CACHE-01 | **Rust** | Axum HTTP server + sled embedded DB; memory-safe background daemon; independent deployment lifecycle from C++ runtime |
| CLI-ORCH-01 | **Python 3.11+** | Typer/Click CLI idioms; direct subprocess spawning for cocotb integration; developer ergonomics |
| TEST-FRAME-01 | **Python + cocotb** | Industry-standard co-simulation harness; Python test authoring preferred by RTL engineers |

## Consequences

**Benefits:**
- Native linkage to Slang and LLVM without FFI overhead in hot path
- Rust cache service isolated — can be restarted without affecting running simulations
- Python CLI aligns with existing EDA tool workflows (questa, vcs, xcelium all have Python wrappers)
- Each language chosen at its area of strength

**Costs/Risks:**
- Three build systems to maintain (CMake/C++20, Cargo/Rust, Python/Poetry)
- FFI boundary between C++ and Rust requires careful ABI design (`component_architecture.md` §4 defines `IBuildService` trait)
- Hiring more specialised than generalist — developers must pick a layer
- Cross-language debugging increases troubleshooting surface

**Mitigations:**
- Strict ABI defined in `docs/architecture/component_architecture.md`; versioned header contracts
- Shared `devsil-common` crate (Rust) + shared C++ headers used as single source of truth for types
- CI matrix compiles both languages on every push

## Alternatives Considered

| Alternative | Rejected Because |
|-------------|-----------------|
| All-C++ | Rust would still be needed for async cache service; duplicating that in C++ adds unearned complexity |
| All-Rust | LLVM has no stable Rust frontend; would require MLIR-Arc via FFI — higher risk, less mature |
| All-Python | Slang and LLVM are C++ libraries; Python bindings would add a fragile middleware layer on the hot path |
| Zig/Go for runtime | Insufficient ecosystem for Slang/LLVM linkage; would force heavy FFI wrapping |

---

*Status: PROPOSED — Awaiting Founder approval.*
