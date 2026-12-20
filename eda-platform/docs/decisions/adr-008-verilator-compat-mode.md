# ADR-008: Verilator Compatibility Mode Boundary

**Status:** Proposed  
**Date:** 2026-11-26  
**Deciders:** Founder  
**Supersedes:** None

---

## Context

Verilator is the de facto open-source industry-standard RTL compiler. Many testbenches, CI pipelines, and third-party IP expect Verilator-produced artifacts. DevSil must support interoperability without violating the GPLv2 license boundary that prohibits linking Verilator code into DevSil binaries. The question is how strict the boundary must be and what the compatibility contract entails.

## Decision

Implement a **strict subprocess boundary** for Verilator compatibility mode:

### Rules
1. Verilator is **never linked** into any DevSil binary — no `-lverilator`, no `#include <verilated.h>` in core sources, no FFI bindings.
2. In compat mode (`--compat verilator`), DevSil spawns Verilator as an external process via `subprocess.Popen` with stdin/stdout pipes.
3. Communication protocol:
   - **Input:** SV source file paths and compile options passed as command-line arguments
   - **Output:** Verilator's stdout captured and parsed for compiled artifact path
4. The compiled artifact (Verilator-produced `.so` or binary) is loaded by the runtime via `dlopen()` — this loads *output*, not *code*, which is permissive under GPLv2 §2(b) (derived work vs mere aggregation).
5. `COMP-BACKEND-01` exposes `IVerilogCompatRunner` interface; the default implementation spawns Verilator, the native implementation emits LLVM IR directly.

### CLI Surface
```bash
devsil compile --compat verilator       # Force Verilator path
devsil sim --compat verilator           # Load Verilator-produced artifact
```

### Gate Control
Compat mode is gated behind `--compat` flag and excluded from default compilation flow. It is classified as an **Optional** priority requirement (SYS-IF-003, ENG-007).

## Consequences

**Benefits:**
- Clean GPLv2 compliance — no copyleft contamination of DevSil codebase
- Existing cocotb/testbench ecosystems that expect Verilator artifacts work unchanged
- DevSil's native compilation path remains fully Apache-licensed
- Future switch to a different compat backend (e.g., Icarus) follows same interface

**Costs/Risks:**
- Verilator version drift between host machine and DevSil expectations
- Compat mode cannot benefit from DevSil's incremental cache unless cache key includes Verilator version
- Artifact format differences between Verilator versions may break assumptions

**Mitigations:**
- Verilator version detected at bootstrap; mismatched version emits `WARN-COMPAT-VERSION` rather than silent failure
- Compat-mode artifacts keyed in cache by `(input_hash, verilator_version, options_hash)` triple
- Version pin declared in CI `actions/setup-node` or equivalent toolchain step

## License Analysis

| Code | License | Relationship |
|------|---------|-------------|
| DevSil core (C++, Rust, Python) | Apache 2.0 | Own code |
| Slang library | Apache 2.0 | Static-linked dependency, no copyleft |
| LLVM library | Apache 2.0 + Runtime Exception | Static-linked, exception covers linking |
| Verilator (spawned process) | GPLv2 | External process; output artifact loaded via dlopen (aggregation, not derivation) |
| cocotb (test framework) | LGPL v2.1 | Python subprocess; separate address space |

The combination is legally compliant because no GPLv2 code is statically or dynamically linked into DevSil binaries. The VCD output from Verilator is plain text, not a derivative work.

## Alternatives Considered

| Alternative | Rejected Because |
|-------------|-----------------|
| Link Verilator statically | GPLv2 copyleft would infect entire DevSil binary; unacceptable |
| Fork Verilator and rename | Legal grey area; maintains adversarial relationship with upstream |
| Rewrite entire parser/backend to match Verilator output exactly | Immense effort with no value-add; deviates from original Slang+LLVM path |
| Skip compat mode entirely | Loses interoperability with existing EDA workflows |

---

*Status: PROPOSED — Awaiting Founder approval.*
