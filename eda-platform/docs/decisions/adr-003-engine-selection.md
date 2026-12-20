# ADR-003: External Engine Selection (Slang + LLVM + Verilator)

**Status:** Proposed  
**Date:** 2026-11-26  
**Deciders:** Founder  
**Supersedes:** None

---

## Context

An RTL simulator requires an HDL parser/front-end, a compilation/optimisation backend, and optionally a compat-mode runner. Each must satisfy: license compatibility with GPLv2-boundary enforcement, API stability, and active maintenance. The product discovery mission (Mission 001) evaluated six candidates across these dimensions.

## Decision

| Role | Engine | License | Integration Mode |
|------|--------|---------|-----------------|
| HDL Frontend | **Slang** (SILKE Labs) | Apache 2.0 | Static library linkage into C++ runtime |
| Compile Backend | **LLVM** (Apache 2.0 + runtime exception) | Apache 2.0 + Exception | Static library linkage; emit native object files |
| Compat Mode Runner | **Verilator** (GPLv2+) | GPLv2 | External process only (never linked) |
| Test Framework | **cocotb + pytest** | LGPL v2.1 | Python subprocess boundary |

## Consequences

**Benefits:**
- Slang provides modern SV parsing with excellent diagnostic quality; Apache 2.0 permits unrestricted use
- LLVM gives production-grade optimisation passes (O0–O3) with stable C++ ABI
- GPLv2 boundary preserved: Verilator never linked into any DevSil binary; spawns as child process
- cocotb's subprocess model creates clean LGPL boundary — neither engine nor runtime touches cocotb code

**Costs/Risks:**
- Slang is younger than Verilog-LRM reference implementations; some obscure constructs may not parse
- LLVM static linkage increases binary size (~200 MB statically linked)
- Verilator compat mode introduces an external dependency whose version we cannot control within our repo
- cocotb versions locked to specific simulator ABI — may break across cocotb releases

**Mitigations:**
- Unsupported Slang constructs produce explicit `UNSUPPORTED-NNN` diagnostics (HDL-002) rather than silent miscompilation
- Static LLVM linked only for release builds; debug builds can use dynamic loading
- Verilator version pinned in CI toolchain manifest; compat-mode tests gated behind version check
- cocotb version specified in `pyproject.toml` with upper bound pin

## Alternatives Considered

| Alternative | Rejected Because |
|-------------|-----------------|
| Verible (Google, Apache 2.0) | Parser-only; lacks elaboration and no downstream compiler pipeline |
| Icarus Verilog | LGPL but mature and limited feature set; parsing gap vs Slang |
| V2 (Antmicro) | Research prototype; no public API stabilization |
| Arcilator (MLIR-based) | Requires MLIR setup complexity beyond MVP scope; deferred to Q3 evaluation |
| GHDL | VHDL-focused, not SystemVerilog |

---

*Status: PROPOSED — Awaiting Founder approval.*
