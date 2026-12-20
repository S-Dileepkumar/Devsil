#pragma once
// dpi_runtime.h — DPI runtime bridge
// T-017: dlopen/dlsym the compiled C/C++ objects (RAII handle);
// marshalling `svLogicVecVal`/`svBitVecVal` ⇄ `ir` SignalValue (2-state/4-state aware per T-010);
// `svScope` push/pop for context functions; time-step call points:
// imported functions at Active region, imported tasks as suspendable Active-region processes.

#include <string>
#include <vector>
#include <map>
#include <unordered_map>
#include <unordered_set>
#include <memory>
#include <functional>

namespace devsil {
namespace runtime {

// RAII handle for a loaded DPI library
class DPILibrary {
public:
    DPILibrary() = default;
    ~DPILibrary();

    // Load a shared library
    bool load(const std::string& path);

    // Check if library is loaded
    bool is_loaded() const { return handle_ != nullptr; }

    // Look up a symbol
    void* lookup(const std::string& symbol_name);

    // Get the library path
    std::string path() const { return path_; }

private:
    void* handle_ = nullptr;
    std::string path_;
};

// ============================================================================
// SignalValue struct (from ir.h, forward-declared for marshalling)
// ============================================================================
struct SignalValue {
    int value;      // 0, 1, or multi-bit mask
    int width;      // bit width
    int state;      // 0=unknown, 1=known0, 2=known1, 3=x, 4=z
};

// Marshalled data types for DPI-SignalValue interop
struct MarshalledVecVal {
    // 2-state: 0 or 1
    // 4-state: 0, 1, x, z
    int state;  // 0=unknown, 1=known0, 2=known1, 3=x, 4=z
    unsigned int bit_mask;  // bit mask for multi-bit values
};

// Marshalled scope state for context functions
struct MarshalledScope {
    int scope_type;  // 0=top, 1=module, 2=program, 3=interface
    int depth;
};

// Marshal SignalValue (ir) to DPI-compatible format
// T-010: 2-state/4-state aware
MarshalledVecVal marshall_signal_value(const SignalValue& ir_val);

// Unmarshall DPI-compatible format to SignalValue
SignalValue unmarshall_signal_value(const MarshalledVecVal& dpi_val);

// Push/pop svScope for context functions
// Returns previous scope state
MarshalledScope push_scope(int scope_type);
MarshalledScope pop_scope(MarshalledScope prev_scope);
int current_scope_depth();

// Time-step call point: queue imported function execution in the Active region
// and flush queued calls deterministically at the Active-region boundary.
void schedule_imported_function(void (*func)(), int priority = 0);
size_t flush_dpi_active_queue();
size_t pending_dpi_calls();

}  // namespace runtime
}  // namespace devsil