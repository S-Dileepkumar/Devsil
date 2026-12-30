# AXI3 VIP Sanity Example

This example provides a scale-oriented AXI3 (32-bit address/data) VIP-style
sanity environment for DevSil. It includes:

- A compact AXI3 memory slave (`rtl/axi3_vip_slave.sv`)
- Directed fixed, incrementing, wrapping, reset, and byte-lane transactions
- A SystemVerilog/UVM-style VIP package (`uvm/axi3_uvm_pkg.sv`)
- A main native-simulation testbench (`axi3_sanity_tb.sv`)
- Source-level covergroup/coverpoint/cross definitions
- A dedicated Makefile

## Run

From this directory:

```sh
make -C ../.. build
make help
make test
```

Or, from the repository root:

```sh
make
make -C example/sanity_checks test DURATION=800
```

With a custom DevSil binary or simulation duration:

```sh
make test DEV_SIL=/path/to/DevSil DURATION=800
```

## Artifacts

- `axi3_sanity_tb.vcd`: IEEE 1364 waveform for GTKWave or another VCD viewer
- `reports/axi3_code_coverage.db`: DevSil SQLite code coverage
- `reports/axi3_code_coverage.html`: DevSil code/branch/toggle HTML coverage

## Current Limitation

The source-level `covergroup`, `coverpoint`, `cross`, illegal, ignore, and auto
bins are test inputs. DevSil's native runtime does not yet sample those
constructs, so this example does not produce a functional coverage score or
report. `make test` checks only the waveform and coverage artifacts emitted by
DevSil itself; it does not infer or synthesize coverage from VCD data.
