# T-004 — LLVM Toolchain Install Plan (report-only)

Deliverable for T-004 (task board). **No install performed** — this document is the
plan. Actual install is gated on Founder approval per project rule (report-and-propose,
never auto-install).

## Current state (verified 2026-11-30)

| Fact | Value |
|---|---|
| LLVM on system | **None** — `llvm-config` absent; `apt-cache policy llvm-dev` → none installed |
| Arch requirement | `component_architecture.md §5` — LLVM **17+** (static link) |
| Apt candidate (Ubuntu Noble 24.04) | `1:18.1.3-1` (universe) — **satisfies 17+** |
| CMake wiring | `CMakeLists.txt:14` + `src/CMakeLists.txt` — `find_package(LLVM QUIET COMPONENTS Support Analysis)` |
| Selected on `LLVM_FOUND` | `add_library(backend ... compiler/llvm_emitter.cc)` with `DEV_SIL_BACKEND_REAL` |

## Gate (must resolve before install)

`src/compiler/llvm_emitter.cc` **does not exist in the tree** (`src/compiler/` holds only
`backend.h` and `stub_backend.cc`). With `LLVM_FOUND=TRUE`, `src/CMakeLists.txt` fails at
configure with a missing source. So installing LLVM is **not sufficient** to activate
`DEV_SIL_BACKEND_REAL` — a working `llvm_emitter.cc` implementing `IBackendEmitter` is a
prerequisite. Sequence:

1. **Implement `llvm_emitter.cc`** (real emitter: IR → LLVM module → object → shared lib;
   PIC; symbol convention `devsil_<module>_<instance>` per §5 invariants; `compile()`
   returns `Success`/`Failed`, never `NotImplemented`).
2. **Install LLVM 18** (below).
3. Reconfigure → `LLVM_FOUND=TRUE` → build green → `DEV_SIL_BACKEND_REAL` active.

T-005 (simulation runtime, external Verilator) is downstream and blocked on the backend
emitting a loadable `.so`.

## Recommended install — Option A: system apt (Noble, LLVM 18)

Dev packages carry the CMake config modules that `find_package(LLVM)` consumes.

```bash
sudo apt-get update
sudo apt-get install -y \
    libllvm18-dev \
    libclang-18-dev
```

- `libllvm18-dev` — LLVM CMake package (`LLVMConfig.cmake`) + static libraries for
  `Support`, `Analysis`, `IRReader`, `BitReader`, `CodeGen`, `Target`, `X86`/`AArch64`
  (target per host), `LinkerFlavor`.
- `libclang-18-dev` — optional; only needed if the emitter uses the Clang C API (it does
  not — we feed IR directly). Include only if a future frontend needs it.

No vcpkg, no vendoring. Matches the "installed deps in `third_party/`" convention only
for Slang; system LLVM via apt is the lighter path and is what `CMakeLists.txt:30` already
proposes (`apt install llvm-dev`).

### Verify install (no build impact yet, emitter absent)

```bash
llvm-config-18 --version          # -> 18.1.x
llvm-config-18 --cmake-dir       # -> /usr/lib/llvm-18/lib/cmake/llvm
cmake -S . -B build-llvm          # clean tree; expect LLVM_FOUND=TRUE
```

## Alternative — Option B: vcpkg

`vcpkg install llvm:x64-linux` (or `llvm-18`). Preferred only if a pinned LLVM version
independent of the distro is required; heavier, longer build. Not recommended here —
Noble's 18.1 already meets the 17+ floor and keeps the toolchain reproducible with apt.

## Post-install validation checklist

- [ ] `llvm-config-18 --version` = 18.1.x
- [ ] Clean reconfigure logs `DevSil LLVM support: TRUE`
- [ ] `cmake --build build` links `backend` against `LLVM` (check `ninja`/make dep graph)
- [ ] `ctest` still 5/5 — `compiler_test.cpp` now expects a real `IBackendEmitter`
      (update its two `stub` assertions to the real backend name + a passing `compile()`)
- [ ] `DEV_SIL_BACKEND_REAL` defined; `DEV_SIL_BACKEND_STUB` off

## Out of scope

- Writing the Verilator compat-mode subprocess (T-005).
- Any GPL linkage — LLVM only; Verilator stays external-process boundary.
