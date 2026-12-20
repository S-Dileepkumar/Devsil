# Design Note — Unified Diagnostics & Multi-Language Compilation Plan

Status: PROPOSED (awaiting Founder gate review)
Related missions: T-016 (diagnostics), T-017 (Verilog/C/C++), T-012 (linter), T-008 (cache)
Date: 2026-12-16

---

## 1. Problem

DevSil today reports issues inconsistently:
- Frontend (Slang) diagnostics print via the adapter; runtime prints to `std::cerr`;
  UVM `uvm_fatal`/`uvm_error` semantics do not exist yet (T-011).
- Only simple SV specimens compile; `.v` (Verilog-1364) support is seeded but not
  enforced; C/C++ co-simulation (DPI-C) is absent.
- No Verilator-style severity discipline (`-Werror-<code>`, suppression, deterministic
  warnings) — required for large-scale regressions and sign-off flows.

Verilator is the reference **model** for severity semantics (info/warning/error/fatal,
per-code suppression, `-Werror-<CODE>` promotion). Per the standing constraint, Verilator
remains an **external process** — we adopt its *behavioral contract*, never its code.

---

## 2. Diagnostics Architecture (T-016)

### 2.1 One funnel, one reporter, stable codes

```
Slang parse ──┐
1364 checks ──┤
DPI elaborate ├─► DiagnosticSink (RAII) ─► ir::CompileUnit::diagnostics ─► final reporter ─► exit code
Lint rules ───┤
Runtime sim ──┤
UVM bridge ───┘
```

- Every stage **emits**; only the final reporter **prints**. `--diag-format gcc|json|msvc`.
- Exit codes are contractual: 0 = pass (warnings allowed), 1 = error, 2 = fatal.
- Codes: `DSV-` (SystemVerilog), `DVL-` (Verilog-1364), `DDPI-` (DPI boundary),
  `DSIM-` (runtime), `DUVM-` (UVM), `DBCK-` (backend/toolchain), `DLNT-` (lint reuse).
- Each diagnostic carries: severity, code, `SourceLocation`, message, `fix_hint`,
  `ieee_clause` (IR additive fields per T-016).

### 2.2 Severity semantics (normative)

| Severity | Continues? | Exit | Example |
|----------|-----------|------|---------|
| Info | yes | 0 | optimization remark |
| Warning | yes | 0 | unused signal (DSV-3001) |
| Error | stops before sim | 1 | SV construct in `.v` (DVL-1101) |
| Fatal | aborts immediately | 2 | delta-cycle overflow (DSIM-9001) |

Policies: no silent misbehavior (unsupported ⇒ Error + clause); no duplicate reports
across stages; Fatal = internal invariant or hard resource limit only; warnings are
deterministic (multi-seed regression requirement).

### 2.3 CLI control (Verilator-modeled, no Verilator code)

```
--Werror-<code>   promote one warning class to error (e.g. --Werror-DSV-3001)
--Wno-<code>      suppress one code
-Wall             all warnings as configured; -Wpedantic IEEE strictness extras
--diag-format     gcc (default) | json | msvc
```

Config file `.devsil-lint.yaml` (T-012) shares the same code namespace.

---

## 3. Multi-Language Plan (T-017)

### 3.1 What is already proven
- T-010 `mixed_top.sv` + `mixed_sub.v`: Slang parses mixed SV+Verilog into one IR.
  We add **language tags** and **strict 1364 enforcement** on top of this.

### 3.2 Verilog-1364 (IEEE 1364-2005)
- Modules tagged `Verilog1364` from Slang syntax kind.
- SV-only constructs inside `.v` ⇒ **Error DVL-1101** (never silently accepted):
  `always_comb/always_ff/always_latch`, `logic` type, `typedef`, `enum`, `struct`,
  `interface`, `modport`, `class`, `package`, `assert property`.
- 1364-deprecated constructs ⇒ **Warning DVL-1102**.
- Full 1364 semantic simulation via the existing native engine (net/reg split maps to
  the T-010 2/4-state SignalValue work).

### 3.3 C and C++ (IEEE 1800-2017 §35 DPI)
Boundary discipline (mirrors the Verilator rule):
- DevSil **never links** C/C++ user code into the DevSil binary.
- C/C++ sources compile **out-of-tree** (system `cc`/`g++`, CMake-provided paths) into
  `build/dpi/` objects with T-008 cache keys (source hash + compiler id + flags).
- At runtime the native engine **dlopens** the objects (RAII handle) and binds DPI
  symbols. dlopen/dlsym failure ⇒ **Fatal DBCK-8002** with actionable fix hint.

Marshalling (data-driven table, single source of truth):

| SV side | C side | Notes |
|---------|--------|-------|
| `bit [n:0]` | `svBitVecVal` | 2-state |
| `logic [n:0]` (import "DPI-C") | `svLogicVecVal` | 4-state; X/Z encoded per §35.5.5 |
| `int/longint/shortint` | `int32_t/int64_t/int16_t` | |
| `string` | `const char*` | context functions only |
| open arrays | `svOpenArrayHandle` | §35.5.6 accessors |

Rules enforced at elaboration:
- `import "DPI"` (plain) + 4-state arg ⇒ **Error DDPI-2001** (§35.5.4 requires DPI-C/context).
- `context` function performing time/event ops ⇒ **Error DDPI-2002**.
- Library missing at elaboration ⇒ **Warning DDPI-2003** (hard failure deferred to
  runtime dlopen → Fatal, so lint-only runs don't require the .so).

Scheduling: imported **functions** call in the Active region (pure, side-effect-free);
imported **tasks** become suspendable Active-region processes; `export`ed SV functions
are registered in a symbol table the C side reaches via `svScope` (§35.6 minimum set).

### 3.4 CLI surface

```
--dpi-lib <dir>        directory of compiled DPI objects (default build/dpi/)
--dpi-include <dir>    extra include path for the out-of-tree compile
--cc <compiler>        override system cc (default: CMake CC)
--cxx <compiler>       override system g++ (default: CMake CXX)
```

### 3.5 Post-MVP pointer (recorded, not scoped)
- Standalone C models (PLI-like cycle-callback API), `bind` of C code, DPI on the
  Verilator external path, VHDL — all deferred; tracked here so scope creep is visible.

---

## 4. Interaction with existing missions

| Mission | Interaction |
|---------|-------------|
| T-008 cache | C/C++ object hashes join the cache key; DPI source change ⇒ object rebuild only |
| T-010 2/4-state | Marshalling correctness depends on SignalValue 4-state form |
| T-011 UVM | `uvm_fatal/error/warning/info` map to Fatal/Error/Warning/Info (DUVM codes) |
| T-012 linter | Lint rules emit through the same sink; `DLNT-` codes; no duplicate stage reports |
| T-016 | This note; foundational — lands first |

## 5. Test strategy (summary)

- Golden diagnostics files per specimen (codes + severities pinned; byte-stable output).
- Severity promotion/suppression matrix tests (`--Werror-`, `--Wno-`).
- 1364 strict rejection tests; DPI marshalling unit tests; dlopen failure path;
  determinism (same seed ⇒ byte-identical VCD with DPI).
- Scale: 10K-file mixed-language incremental compile — cache hit >60% on one-file edit.

## 6. Risks

| Risk | Mitigation |
|------|-----------|
| Slang version drift changes diagnostic text | Codes are ours; text changes only touch golden files |
| dlopen ABI mismatch (C++ name mangling) | `extern "C"` mandate for DPI exports; checked at dlsym |
| 1364 subset too strict initially | `--Wno-DVL-1101` escape hatch documented as non-conformant mode |
| GPLv2 creep via C toolchain flags | Toolchain invocation strings reviewed in code-review gate; ADR boundary doc |
