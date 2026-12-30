# DevSil — Prerequisites

What you need to build, test, and optionally run each layer of DevSil.
Checked against this machine (Noble/WSL2) on 2026-12-07.

## 1. Languages you are expected to work in

| Language | Role | Where |
|---|---|---|
| C++20 | All product code (mandatory standard, RAII, no raw new/delete) | `src/`, `tests/` |
| SystemVerilog | Input RTL designs (the product's *input language*) | `tests/specimens/*.sv` |
| CMake (CMakeDsl) | Build definition | `CMakeLists.txt`, `cmake/` |
| Bash | Dev/test scripts | `scripts/*.sh`, `tests/tools/regress.py` |
| Python 3 | Test helpers only | `tests/tools/regress.py` |

You do **not** need: Verilog/VHDL toolchains, UVM, Tcl (except `DartConfiguration.tcl`
is leftover noise), or any AI stack.

## 2. Mandatory core toolchain

| Tool | Minimum | Status here | Check command (evidence) |
|---|---|---|---|
| CMake | ≥ 3.22 | installed | `cmake --version` |
| g++ or clang | g++ ≥ 11 / clang ≥ 14 (C++20) | g++ present | `g++ --version` |
| Make or Ninja | any | Make | `make --version` |
| GoogleTest | **vendored** at `third_party/googletest` (v1.15.2) — do NOT install | present | `ls third_party/googletest` |
| OpenSSL dev | required for T-008 smart-rebuild cache (SHA-256); **optional** — builds in stub mode without it | check | `find_package(OpenSSL)` result on CMake configure |
| Python 3 | for `tests/tools/regress.py` | installed | `python3 --version` |

Linux package-manager setup:

```bash
# Debian/Ubuntu
sudo apt-get update
sudo apt-get install -y build-essential cmake ninja-build git python3 libssl-dev

# Fedora/RHEL-family
sudo dnf install -y gcc-c++ cmake ninja-build make git python3 openssl-devel

# Arch Linux
sudo pacman -S --needed base-devel cmake ninja git python openssl
```

DevSil does not install these packages automatically. Report a missing command
before building instead of assuming it is available.

## 3. Optional dependency A — Slang frontend (Apache 2.0)

- Real adapter: `src/frontend/slang_adapter.cc` + **Slang library**.
- Without it: CMake auto-falls back to `stub_frontend.cc` (`DEV_SIL_FRONTEND_STUB`) —
  builds succeed, but RTL parsing is not real.
- Installed location here: `third_party/slang-install` (already on `CMAKE_PREFIX_PATH`).
- Install plan if missing (never auto-install — policy): `vcpkg install slang:x64-linux`
  or build from source into `third_party/slang-install`.
- Evidence: `cmake` configure log prints `slang: TRUE/FALSE` in the Dependency Status block.

## 4. Optional dependency B — LLVM backend (Apache 2.0)

- Real backend: `src/compiler/llvm_emitter.cc` (`DEV_SIL_BACKEND_REAL`), T-009 work.
- Without it: falls back to `stub_backend.cc` (`DEV_SIL_BACKEND_STUB`).
- CMake needs the **CMake config package**, not just tools:
  1. Enable `universe`, install the dev package:
     `sudo add-apt-repository universe && sudo apt-get update && sudo apt-get install -y libllvm18-dev`
     (package name may be `llvm-18-dev` depending on index — search:
     `apt-cache search -n "^lib?llvm.*-dev"`)
  2. Get the config dir (note: flag is `--cmakedir`, **no hyphen**):
     `llvm-config-18 --cmakedir` → expect `/usr/lib/llvm-18/lib/cmake/llvm`
  3. Verify config files exist: `ls "$(llvm-config-18 --cmakedir)/LLVMConfig.cmake"`
  4. Configure: `cmake -S . -B build -DLLVM_DIR="$(llvm-config-18 --cmakedir)"`
- `clang-18`/`lld-18` are **not required** for the text-emitter path (Phase 1 links no
  LLVM at all; even the real backend emits `.ll` text in Phase 1).
- Fallback source: official LLVM apt repo (`https://apt.llvm.org`, Noble, 18) or
  `vcpkg install llvm:x64-linux` (see `eda-platform/docs/roadmap/llvm-install-plan.md`).

## 5. Optional external tool — Verilator (GPLv2)

- Used **only as an external process** for parity testing (VCD equivalence).
  **Never linked into DevSil binaries** (standing constraint).
- Enable script: `scripts/enable_verilator5.sh`; parity suite:
  `tests/native_verilator_parity_test`.
- DevSil builds and its ctest suite run without Verilator; the parity test is skipped.

## 6. In-repo knowledge/reference (not tools)

- `Claude_EDA_DV_Knowledge_Base/` — numbered topic briefs (frontend, simulation, UVM,
  formal, assertions, coverage, debug) + `knowledge.sqlite` index.
- `textbook_ref/` — compiler/HDL PDFs (Cooper, Aho, Navabi, Demicheli, IEEE 1800 excerpts).
- `graphify-out/` — knowledge-graph export (query via `/graphify` skill).

## 7. Quick verification sequence (run top-to-bottom)

```bash
g++ --version
cmake --version
make --version
python3 --version
ls third_party/googletest third_party/slang-install
llvm-config-18 --cmakedir        # if installed
make
make test
```

Green ctest + Dependency Status block showing slang/llvm as you expect = prerequisites
satisfied for the current mission.

## 8. Installing DevSil

From the repository root, build and install the executable to a user-writable
prefix:

```bash
cmake --version
c++ --version
make
make install PREFIX="$HOME/.local"
export PATH="$HOME/.local/bin:$PATH"
devsil --help
```

The default install prefix is `/usr/local`; installing there may require elevated
permissions. For the complete Linux setup, optional Slang installation, PATH
configuration, and usage examples, see the repository-root
[`INSTALL.md`](../../INSTALL.md). For a direct CMake workflow, configure and build
first, then run `cmake --install build --prefix "$HOME/.local"`. Slang is required
for real RTL parsing; LLVM and Verilator are optional integrations.
