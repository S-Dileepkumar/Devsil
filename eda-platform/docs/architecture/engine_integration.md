# DevSil Engine Integration Strategy

> **Document purpose:** Document how external EDA engines (Slang, LLVM, Verilator, cocotb) are integrated, constrained, and abstracted to meet license and correctness requirements.
> **Status:** Proposed — awaiting Founder approval
> **Related:** `research/open_source_engine_matrix.md`, `research/licensing_risk_register.md`

---

## 1. Integration Philosophy

DevSil integrates external engines exclusively at defined software boundaries. No engine symbol is linked directly into DevSil binaries except where the engine license explicitly permits it (Apache 2.0 + LLVM exception). All other integrations use the subprocess-or-shared-library boundary pattern.

---

## 2. Slang Frontend (HDL-FRONTEND-01)

### Integration Method
Shared library link (`libslang.so` / `libslang.a`). Apache 2.0 licensed — compatible with DevSil MIT licensing.

### API Surface Used
- `slang::source::SourceManager` — file management
- `slang::ast::Compilation` — top-level compilation unit
- `slang::ast::SemanticModel` — name resolution (deferred to Q2+)
- `slang::diagnostics::DiagnosticEngine` — error/warning capture

### License Compliance
- Include `third-party/slang/LICENSE` in distribution
- Preserve all NOTICE files from Slang distribution
- No derivative work claim on Slang internals; adapter layer wraps, does not modify

### Abstraction Boundary
`ISlangAdapter` interface defined in `src/frontend/adapter.h`. All Slang-specific types scoped inside `src/frontend/slang_impl/`. Production code calls only the interface.

---

## 3. LLVM Backend (COMP-BACKEND-01)

### Integration Method
Statically linked LLVM libraries (`libLLVM*.a`). LLVM 17+ dual-licensed Apache 2.0 + LLVM exception. The LLVM exception explicitly permits generating and linking object files without propagating LLVM's license to the generated code.

### Subsystems Linked
- `LLVMCore` — IR construction
- `LLVMCodeGen` — code emission
- `LLVMTarget*` — target-specific backends (X86, ARM)
- `LLVMSupport` — utility primitives
- Excluded: `LLVMInterpreter` (JIT), `LLVMExecutionEngine` (post-MVP gate)

### License Compliance
- Include `third-party/llvm/LICENSE.TXT` and `NOTICE` in distribution
- Generated object files carry no LLVM license obligation
- JIT subsystem remains unlinked (macro-gated)

### Abstraction Boundary
`IBackendEmitter` interface in `src/compiler/backend.h`. LLVM headers confined to `src/compiler/llvm_impl/`.

---

## 4. Verilator Compatibility Mode (COMP-BACKEND-01 · conditional)

### Integration Method
External subprocess spawned via `std::process::Command` (C++) or `subprocess.run()` (Python). Communicates via stdin/stdout text protocol.

### Boundary Enforcement (NON-NEGOTIABLE)
- **Never** `dlopen` libverilator
- **Never** link `-lverilator` into any DevSil binary
- Communication strictly via pipe (text-based SV compile command → VCD output)
- `nm`/`objdump` verification required in CI pipeline (see §7)

### License Compliance
- Verilator GPL v2 applies only to its own process image
- DevSil process running alongside Verilator is NOT a derivative work
- This boundary is verified quarterly by binary inspection (see `docs/licenses/gpl-boundary-check.md`)

---

## 5. cocotb Test Framework (TEST-FRAME-01)

### Integration Method
Python subprocess launching `pytest` with cocotb extensions. The simulator binary is invoked by cocotb as a separate native process.

### Boundary Enforcement
- cocotb LGPL 2.1+ applies to the Python testbench code, not the DevSil simulator
- The simulator binary remains MIT-licensed C++
- Users can relink cocotb independently (LGPL compliance satisfied by process boundary)

### Attribution
Include `third-party/cocotb/LICENSE` and acknowledgment in `NOTICES` file.

---

## 6. Build Dependencies Summary

| Dependency | Linking Method | License | Risk Level | Boundary Enforced |
|------------|---------------|---------|------------|-------------------|
| Slang | Static lib | Apache 2.0 | LOW | Source files only in `src/frontend/slang_impl/` |
| LLVM | Static lib | Apache 2.0 + Exception | LOW | Source files only in `src/compiler/llvm_impl/` |
| axum (Rust cache server) | Cargo dep | MIT | LOW | Self-contained in `crates/cache-service/` |
| serde | Cargo dep | MIT/Apache-2.0 | LOW | Internal only |
| sled | Cargo dep | MIT | LOW | Internal only |
| Verilator | External process | GPLv2 | HIGH | Subprocess boundary, CI-verifiable |
| cocotb | Python dep | LGPL 2.1+ | MEDIUM | Subprocess boundary |
| pytest | Python dep | MIT | LOW | Standard Python package |
| Typer | Python dep | MIT | LOW | Standard Python package |

---

## 7. Compliance Verification in CI

Add to `.github/workflows/license-verify.yml`:

```yaml
- name: Verify no GPL symbols in DevSil binary
  run: |
    nm $(which devsil) 2>/dev/null | grep -i verilator && exit 1 || true
    objdump -T $(which devsil) 2>/dev/null | grep -i slang && exit 1 || true
    echo "No prohibited symbols found"

- name: Validate third-party license attributions
  run: python scripts/validate_licenses.py --allowed APACHE-2.0 MIT BSD-3 LLVM-exception LGPL-2.1+
```

---

## 8. Subprocess Protocol Specifications

### Verilator Compatibility Mode Protocol

**Input (stdin):**
```
VERILATOR_COMPILE
-sv
+define+TOPLEVEL=top_module
+define+IMPLEMENTS_IT=true
path/to/design.sv
```

**Output (stdout):**
```
VERILATOR_COMPILED:<object_path>
```
or
```
VERILATOR_ERROR:<diagnostic_text>
```

### cocotb Simulation Protocol

cocotb communicates with the simulator via environment variables and command-line arguments only:
- `SIM` = path to DevSil simulator binary
- `TOPLEVEL` = top module name
- `SIM_ARGS` = additional simulator flags (space-separated)

DevSil simulator must accept these arguments and respond with exit code 0 on pass, non-zero on failure.

---

*Status: PROPOSED — Integration boundaries finalized pending Founder review.*
