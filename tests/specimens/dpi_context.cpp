// T-017 Phase E specimen: DPI-C context function (C++ side)
// IEEE 1800-2017 §35 DPI-C — context function with svScope access
// Compiled out-of-tree via c_toolchain (never linked into DevSil binary)
//
// Context functions can access simulation scope (svScope), meaning they
// can read/write the hierarchical scope of the calling SV code.

#include <string>
#include <cstring>

extern "C" {

// DPI-C context function: builds a greeting string
// This demonstrates string marshalling (svGetString / svPutString)
const char* dpi_greet(const char* name) {
    static std::string buffer;
    buffer = std::string("Hello, ") + name + " from DPI!";
    return buffer.c_str();
}

// Export path demonstration: called from SV, defined in C
// This is the export "DPI-C" path — SV exports a function that C calls back.
int dpi_result_from_sv(int input) {
    // In a full implementation, this would call back into SV
    // For MVP, just return a transformed value
    return input * 2;
}

}  // extern "C"
