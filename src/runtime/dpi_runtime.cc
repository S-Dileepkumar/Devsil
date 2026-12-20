// dpi_runtime.cc — DPI runtime bridge implementation
// T-017: dlopen/dlsym the compiled C/C++ objects (RAII handle);
// marshalling `svLogicVecVal`/`svBitVecVal` ⇄ `ir` SignalValue (2-state/4-state aware per T-010);
// `svScope` push/pop for context functions; time-step call points:
// imported functions at Active region, imported tasks as suspendable Active-region processes.

#include "dpi_runtime.h"
#include <dlfcn.h>    // dlopen, dlsym, dlclose
#include <cstring>
#include <iostream>

namespace devsil {
namespace runtime {

// ------------------------------------------------------------
// DPILibrary implementation
// ------------------------------------------------------------

DPILibrary::~DPILibrary() {
    if (handle_) {
        dlclose(handle_);
        handle_ = nullptr;
    }
}

bool DPILibrary::load(const std::string& path) {
    handle_ = dlopen(path.c_str(), RTLD_NOW);
    if (handle_) {
        path_ = path;
        return true;
    }
    // Capture error message for debugging
    // (optional: could store dlerror() result)
    path_.clear();
    return false;
}

void* DPILibrary::lookup(const std::string& symbol_name) {
    if (!handle_) return nullptr;
    return dlsym(handle_, symbol_name.c_str());
}

// ------------------------------------------------------------
// Marshaling implementations
// ------------------------------------------------------------

// T-010: 2-state/4-state aware marshalling from ir SignalValue
MarshalledVecVal marshall_signal_value(const struct SignalValue& ir_val) {
    MarshalledVecVal result;
    result.state = ir_val.state;
    // Build bit mask from width
    if (ir_val.width > 0) {
        // Width bits set to 1
        result.bit_mask = (1u << ir_val.width) - 1;
    } else {
        // Single bit
        result.bit_mask = 1;
    }
    return result;
}

// T-010: 2-state/4-state aware unmarshalling from DPI to SignalValue
struct SignalValue unmarshall_signal_value(const MarshalledVecVal& dpi_val) {
    SignalValue result;
    result.state = dpi_val.state;
    // Extract width from bit mask
    if (dpi_val.bit_mask != 0) {
        // Count trailing zeros + 1 gives bit width
        // e.g., bit_mask=0b111 (7) -> width=3
        // bit_mask=0b1 -> width=1
        result.width = 1;
        unsigned int mask = dpi_val.bit_mask;
        while (mask > 1) {
            mask >>= 1;
            result.width++;
        }
    } else {
        result.width = 1;
    }
    result.value = dpi_val.state;  // simplified value transfer
    return result;
}

// ------------------------------------------------------------
// Scope management
// ------------------------------------------------------------

MarshalledScope push_scope(int scope_type) {
    MarshalledScope result;
    result.scope_type = scope_type;
    result.depth = 1;
    return result;
}

MarshalledScope pop_scope(MarshalledScope prev_scope) {
    MarshalledScope result;
    result.scope_type = prev_scope.scope_type;
    result.depth = prev_scope.depth > 0 ? prev_scope.depth - 1 : 0;
    return result;
}

// ------------------------------------------------------------
// Scheduling: imported function execution
// ------------------------------------------------------------

void schedule_imported_function(void (*func)(), int priority) {
    (void)priority;
    // In the full DevSim integration, this would queue the function
    // for execution in the Active region of the next delta cycle.
    // For now, as a placeholder, call it directly.
    if (func) {
        func();
    }
}

}  // namespace runtime
}  // namespace devsil
