# Mission T-047 - AXI3 VIP Sanity Example

- **Objective:** Provide a scale-oriented AXI3 SystemVerilog/UVM sanity environment
  that runs with DevSil and exercises its native simulation and coverage outputs.
- **Scope:** AXI3 memory slave, directed fixed/incrementing/wrapping transactions,
  reset activity, byte strobes, response channels, UVM-style classes and covergroups,
  and Make targets. The covergroups are test inputs, not separately measured by
  an external coverage implementation.
- **Out of scope:** Native sampling of covergroups and replaceable external VIP.
- **Validation:** Make help/dry-runs pass. Full end-to-end execution requires a
  built DevSil executable.
- **Known limitations:** Source covergroups are not sampled by the native runtime;
  the example reports only coverage metrics emitted by DevSil itself.
