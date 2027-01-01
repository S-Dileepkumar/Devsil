# Install DevSil on Linux

This guide builds DevSil from source, installs it under your home directory,
and makes the lowercase `devsil` command available in new terminals. It does
not require `sudo` after the system build tools are installed.

## 1. Install build tools

Choose the commands for your Linux distribution.

**Debian/Ubuntu**

```bash
sudo apt-get update
sudo apt-get install -y build-essential cmake ninja-build git python3 zlib1g-dev libssl-dev
```

**Fedora/RHEL-family**

```bash
sudo dnf install -y gcc-c++ cmake ninja-build make git python3 zlib-devel openssl-devel
```

**Arch Linux**

```bash
sudo pacman -S --needed base-devel cmake ninja git python zlib
```

DevSil requires CMake 3.22 or newer and a C++20 compiler. Verify before
building:

```bash
cmake --version
c++ --version
```

## 2. Get the source

```bash
git clone https://github.com/S-Dileepkumar/Devsil.git
cd Devsil
```

## 3. Build Slang for SystemVerilog parsing

Slang is required for real Verilog/SystemVerilog parsing. Without it DevSil
builds with a stub frontend and cannot analyze RTL designs. Build the tested
Slang v12.2 source into the prefix that DevSil detects automatically:

```bash
git clone --depth 1 --branch v12.2 \
  https://github.com/MikePopoloski/slang.git third_party/slang-src
cmake -S third_party/slang-src -B third_party/slang-build -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_INSTALL_PREFIX="$PWD/third_party/slang-install" \
  -DSLANG_INCLUDE_TESTS=OFF \
  -DSLANG_INCLUDE_TOOLS=OFF \
  -DSLANG_INCLUDE_PYLIB=OFF
cmake --build third_party/slang-build --parallel
cmake --install third_party/slang-build
```

LLVM and Verilator are optional. LLVM is needed for the LLVM compiled backend;
Verilator is used only as a separate external simulator. The native simulator
does not require either.

## 4. Build, test, and install

From the DevSil repository root:

```bash
make
make test
make install PREFIX="$HOME/.local"
```

The install includes both `DevSil` (the original executable name) and the
lowercase `devsil` command.

## 5. Put `devsil` on your PATH

For Bash, add the user-local install directory to your shell startup file:

```bash
printf '\nexport PATH="$HOME/.local/bin:$PATH"\n' >> "$HOME/.bashrc"
source "$HOME/.bashrc"
```

For Zsh, use `~/.zshrc` instead of `~/.bashrc`. To use it only in the current
terminal, run:

```bash
export PATH="$HOME/.local/bin:$PATH"
```

## 6. Verify and run

```bash
command -v devsil
devsil --help
devsil tests/specimens/adder.sv
devsil tests/specimens/ff_counter.sv --sim native --duration 1000
```

The final command runs native simulation and writes a waveform beside the RTL
input. Run `devsil` from the directory containing your input files, or pass
their full paths.

### Advanced CLI usage

```bash
# Parse only (no simulation)
devsil tests/specimens/ff_counter.sv --parse

# Compile only (LLVM IR)
devsil tests/specimens/ff_counter.sv --compile

# Native simulation with JSON output
devsil tests/specimens/ff_counter.sv --sim native --duration 1000 --sim-json

# Native simulation with coverage and UCIS XML export
devsil tests/specimens/ff_counter.sv --sim native --duration 1000 --coverage --coverage-xml coverage.xml

# Transcript capture
devsil tests/specimens/ff_counter.sv --sim native --duration 1000 --tee transcript.log
```

## 7. Optional: Build external benchmarks for compliance testing

```bash
# common_cells (87% pass rate with included primitives)
cd external_benchmarks/common_cells
make

# sv-tests compliance suite (67% pass rate, gaps are unsupported SV constructs)
cd ../sv-tests
make
```

## Uninstall

Remove the user-local installation:

```bash
rm -f "$HOME/.local/bin/devsil" "$HOME/.local/bin/DevSil"
```

If you added the PATH line above, remove that line from your shell startup
file. The source checkout and build directory can be kept for future updates.
