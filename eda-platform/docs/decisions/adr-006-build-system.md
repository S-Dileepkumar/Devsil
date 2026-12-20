# ADR-006: Build System and Dependency Management

**Status:** Proposed  
**Date:** 2026-11-26  
**Deciders:** Founder  
**Supersedes:** None

---

## Context

DevSil has three language ecosystems (C++20, Rust, Python) plus three major external dependencies (Slang, LLVM, Verilator). The build system must handle: finding and linking external libs, configuring cross-language targets, supporting debug/release/perf profiles, and reproducing builds in CI with deterministic toolchain versions.

## Decision

Adopt a **hybrid build system**:

| Component | Build Tool | Dependency Resolution |
|-----------|-----------|----------------------|
| C++ core (all layers except cache svc) | **CMake 3.22+** | FindPkgConfig + vcpkg-managed Slang/LLVM |
| Cache service (BUILD-CACHE-01) | **Cargo (Rust)** | `Cargo.toml` with pinned versions |
| CLI (CLI-ORCH-01) + tests | **Poetry** | `pyproject.toml` with pinned deps |
| End-to-end integration | **CMake custom targets** calling Poetry + Cargo |

Top-level `CMakeLists.txt` is the entry point:

```cmake
# Top-level CMakeLists.txt
cmake_minimum_required(VERSION 3.22)
project(devsil VERSION 0.1.0 LANGUAGES CXX)

# Find external deps
find_package(slang REQUIRED)
find_package(LLVM REQUIRED COMPONENTS Support Analysis)

# Build C++ core
add_subdirectory(src/core)

# Invoke Cargo for cache service
execute_process(
  COMMAND cargo build --release
  WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}/src/cache_svc
  RESULT_VARIABLE CARGO_RESULT
)

# Invoke Poetry for CLI
execute_process(
  COMMAND poetry install
  WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}/src/cli
  RESULT_VARIABLE POETRY_RESULT
)
```

`vcpkg.json` pins exact versions of Slang and LLVM for reproducible builds. CI uses GitHub Actions with cached vcpkg binary packages.

## Consequences

**Benefits:**
- Single entry point (`cmake --build .`) for most developers
- CMake handles C++ cross-platform concerns; Cargo and Poetry manage their own ecosystems
- vcpkg pinning ensures identical upstream dependency versions across machines
- Poetry environment isolation prevents Python dep conflicts with system packages

**Costs/Risks:**
- Three package managers to learn and maintain
- `execute_process` in CMake is synchronous and opaque on failure — custom scripts improve this
- vcpkg triplet selection (`x64-linux` vs `arm64-linux`) must be coordinated with Cargo/Rust target triples
- CMake doesn't natively understand Python or Rust; integration is fragile

**Mitigations:**
- Wrapper script `scripts/build.sh` encapsulates the three-toolchain invocation with clear error messages
- CI workflow validates toolchain versions before CMake configure step
- `scripts/ci/install-deps.sh` caches vcpkg package downloads between runs

## Alternatives Considered

| Alternative | Rejected Because |
|-------------|-----------------|
| Meson | No native Rust or Python integration; would need subprocess glue anyway |
| Bazel | Steep learning curve; overkill for a single-repo project with few languages |
| Justfile-only orchestration | Loses CMake's cross-compilation and generator features |
| Cargo workspaces containing C++ via `cc` crate | Rust FFI to LLVM/Slang is immature; C++ build stack more reliable |

---

*Status: PROPOSED — Awaiting Founder approval.*
