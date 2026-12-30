# AXI3 VIP Sanity Example

This example provides a scale-oriented AXI3 (32-bit address/data) VIP-style
sanity environment for DevSil. It includes:

- A compact AXI3 memory slave (`rtl/axi3_vip_slave.sv`)
- Directed fixed, incrementing, wrapping, reset, and byte-lane transactions
- A SystemVerilog/UVM-style VIP package (`uvm/axi3_uvm_pkg.sv`)
- A main native-simulation testbench (`axi3_sanity_tb.sv`)
- Source-level covergroup/coverpoint/cross definitions
- A VCD-derived functional coverage reporter
- A dedicated Makefile

## Run

From this directory:

```sh
make help
make test
```

From the repository root, the same example can be run with:

```sh
make axi3-sanity AXI3_DURATION=800 MIN_FUNCTIONAL_COVERAGE=50
```

With a custom DevSil binary or simulation duration:

```sh
make test DEV_SIL=/path/to/DevSil DURATION=800
```

Set a measured functional coverage threshold:

```sh
make test MIN_FUNCTIONAL_COVERAGE=60
```

## Artifacts

- `axi3_sanity_tb.vcd`: IEEE 1364 waveform for GTKWave or another VCD viewer
- `reports/axi3_code_coverage.db`: DevSil SQLite code coverage
- `reports/axi3_code_coverage.html`: DevSil code/branch/toggle HTML coverage
- `reports/axi3_functional_coverage.json`: machine-readable measured AXI bins
- `reports/axi3_functional_coverage.html`: printable functional coverage report

The VCD reporter measures actual AXI handshake observations:

- AW/AR burst type and length
- Fixed/incrementing/wrapping write/read bursts
- Address regions
- WSTRB lane combinations and WLAST
- BRESP/RRESP response classes
- RLAST
- Reset activity
- Write-length x burst cross

## Current Limitation

The source-level `covergroup`, `coverpoint`, `cross`, illegal, ignore, and auto
bins are intentionally included for UVM/VIP realism. DevSil's native runtime
does not yet sample those constructs, so it does not report them in the code
coverage HTML. The Python reporter in `scripts/` is the measured functional
coverage source for this example. It reports only bins observed in the VCD and
does not fabricate a score for unimplemented covergroups.
