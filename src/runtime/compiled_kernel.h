#pragma once
// T-024 — LLVM Compiled-Kernel Runtime Bridge
// Compiles an IR CompileUnit via LlvmMachineEmitter into a position-independent
// shared library (.so), dlopens it with RAII cleanup, binds signal storage,
// and executes native machine code ticks inside ISimulationEngine.

#include "engine.h"
#include "waveform.h"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace devsil {
namespace runtime {

class CompiledKernel {
public:
    CompiledKernel() = default;
    ~CompiledKernel();

    CompiledKernel(const CompiledKernel&) = delete;
    CompiledKernel& operator=(const CompiledKernel&) = delete;

    bool load(const std::string& so_path, const std::string& tick_symbol);
    bool is_loaded() const { return handle_ != nullptr && tick_fn_ != nullptr; }

    void tick();
    void* signal_ptr(const std::string& name) const;

private:
    void* handle_ = nullptr;
    void (*tick_fn_)() = nullptr;
    std::string so_path_;
};

// Factory: creates a CompiledSimEngine backed by LLVM machine codegen + dlopen.
std::unique_ptr<ISimulationEngine> create_compiled_simulator(
    IWaveformWriter* writer = nullptr, int opt_level = 2);

}  // namespace runtime
}  // namespace devsil
