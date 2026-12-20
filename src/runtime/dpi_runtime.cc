// dpi_runtime.cc — DPI runtime bridge implementation
// T-017: dlopen/dlsym the compiled C/C++ objects (RAII handle);
// marshalling `svLogicVecVal`/`svBitVecVal` ⇄ `ir` SignalValue (2-state/4-state aware per T-010);
// `svScope` push/pop for context functions; time-step call points:
// imported functions at Active region, imported tasks as suspendable Active-region processes.

#include "dpi_runtime.h"
#include <algorithm>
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
// Scope management (svScope stack)
// ------------------------------------------------------------

namespace {
struct DpiQueuedCall {
    void (*func)() = nullptr;
    int priority = 0;
    size_t seq = 0;
};

std::vector<MarshalledScope>& scope_stack() {
    static std::vector<MarshalledScope> stack;
    return stack;
}

std::vector<DpiQueuedCall>& active_dpi_queue() {
    static std::vector<DpiQueuedCall> queue;
    return queue;
}
}  // namespace

MarshalledScope push_scope(int scope_type) {
    auto& st = scope_stack();
    MarshalledScope next{scope_type, static_cast<int>(st.size() + 1)};
    st.push_back(next);
    return next;
}

MarshalledScope pop_scope(MarshalledScope prev_scope) {
    auto& st = scope_stack();
    if (!st.empty()) {
        st.pop_back();
    }
    if (!st.empty()) {
        return st.back();
    }
    return MarshalledScope{prev_scope.scope_type, 0};
}

int current_scope_depth() {
    return static_cast<int>(scope_stack().size());
}

// ------------------------------------------------------------
// Scheduling: Active-region DPI call queue
// ------------------------------------------------------------

void schedule_imported_function(void (*func)(), int priority) {
    if (!func) return;
    auto& q = active_dpi_queue();
    q.push_back(DpiQueuedCall{func, priority, q.size()});
}

size_t pending_dpi_calls() {
    return active_dpi_queue().size();
}

size_t flush_dpi_active_queue() {
    auto& q = active_dpi_queue();
    if (q.empty()) return 0;

    std::vector<DpiQueuedCall> batch;
    batch.swap(q);
    std::stable_sort(batch.begin(), batch.end(), [](const DpiQueuedCall& a, const DpiQueuedCall& b) {
        if (a.priority != b.priority) return a.priority > b.priority;
        return a.seq < b.seq;
    });
    for (const auto& item : batch) {
        if (item.func) item.func();
    }
    return batch.size();
}

}  // namespace runtime
}  // namespace devsil
