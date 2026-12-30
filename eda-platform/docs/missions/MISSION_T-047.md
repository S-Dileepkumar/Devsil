# Mission T-047 - AXI3 VIP Sanity Example

- **Objective:** Provide a scale-oriented AXI3 SystemVerilog/UVM sanity environment
  that runs with DevSil and emits code and VCD-derived functional coverage reports.
- **Scope:** AXI3 memory slave, directed fixed/incrementing/wrapping transactions,
  reset activity, byte strobes, response channels, UVM-style classes and covergroups,
  VCD functional bin reporting, and Make targets.
- **Out of scope:** Native sampling of covergroups and replaceable external VIP.
- **Validation:** Make help/dry-runs pass; Python syntax checks pass; a synthetic VCD
  exercise produced measured write/read handshakes and HTML/JSON output. Full
  end-to-end execution requires a built DevSil executable.
- **Known limitations:** Source covergroups are not sampled by the native runtime.
  The HTML/JSON functional report is derived directly from VCD handshake values.
