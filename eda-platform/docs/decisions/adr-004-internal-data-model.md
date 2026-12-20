# ADR-004: Internal Data Model Representation

**Status:** Proposed  
**Date:** 2026-11-26  
**Deciders:** Founder  
**Supersedes:** None

---

## Context

The HDL frontend produces an AST from Slang, which must be transformed into an internal representation usable by both the compiler backend (LLVM emission) and the simulation runtime (delta-cycle scheduler). The data model must preserve source locations for diagnostics, support hierarchical signal naming, and be serialisable for cache storage.

## Decision

Adopt a **directed-graph IR** with two representations layered on top of each other:

### Layer 1: Slang AST (transient)
- Consumed only during the parsing/elaboration phase
- Never persisted; discarded after IR construction
- Access via Slang C++ API directly from `HDL-FRONTEND-01`

### Layer 2: DevSil IR (persistent, serialisable)
- Modules are nodes in a directed graph; edges represent signal connectivity
- Each module node contains:
  - Name, location (file:line:col)
  - Port list (name, direction, width, type)
  - Parameter list (name, default value, type)
  - Instance list (child module reference + port bindings)
  - Procedural blocks (always_comb / always_ff) as ops graph
- Signals referenced by hierarchical name string: `top.u_inst0.sig_name`
- UUID v4 primary keys on all graph nodes

### Cache format
- IR serialised as flatbuffers-compatible protobuf schema
- Content-hash computed over canonical byte representation (sorted fields)
- Stored in sled under hash key alongside compiled object file path

## Consequences

**Benefits:**
- Graph structure natural for incremental rebuild — changed modules propagate through edge graph
- Hierarchical signal names enable direct mapping to VCD `$scope` sections
- Source-location preservation enables precise diagnostics (ERR-001)
- Deterministic canonical serialization ensures reproducible cache keys (NFR-REL-002)
- UUID PKs prevent collisions when multiple projects share the same cache namespace

**Costs/Risks:**
- Graph traversal algorithms (topological sort, cycle detection) must be implemented from scratch
- Serialization schema must version carefully — breaking changes corrupt old cache entries
- Dual representation (AST + IR) doubles initial development effort for frontend

**Mitigations:**
- Topological sort reused from standard algorithms library; cycle detection uses Tarjan's algorithm
- Protobuf schema evolution handled via oneof optional fields for deprecated fields
- Builder pattern isolates AST→IR translation in a single function per module

## Alternatives Considered

| Alternative | Rejected Because |
|-------------|-----------------|
| Keep Slang AST as long-lived IR | Slang AST not serialisable outside Slang process; ties cache to exact Slang version |
| Flat struct-of-arrays per module | Poor support for hierarchical instantiation; graph edges implicit |
| JSON text IR | Human-readable but slow to parse; large file sizes for big designs |
| MLIR dialect | Over-engineered for MVP; requires entire MLIR build stack |

---

*Status: PROPOSED — Awaiting Founder approval.*
