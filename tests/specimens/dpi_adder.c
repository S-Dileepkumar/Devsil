// T-017 Phase E specimen: DPI-C pure function adder (C side)
// IEEE 1800-2017 §35 DPI-C — pure function, 2-state only
// Compiled out-of-tree via c_toolchain (never linked into DevSil binary)

int dpi_adder(int a, int b) {
    return a + b;
}
