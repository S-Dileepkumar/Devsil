// COMP-BACKEND-05 — T-009 Phase 3: real LLVM machine-code emitter.
// Builds a real llvm::Module, runs a PassBuilder pipeline at the requested
// opt_level, and emits an object file. Compiled only under DEV_SIL_BACKEND_REAL.
#pragma once
#include "backend.h"
#include <memory>

namespace devsil {
namespace compiler {

class LlvmMachineEmitter final : public IBackendEmitter {
public:
    CompileResponse compile(const CompileRequest& req) override;
    std::string get_backend_name() const override { return "llvm-machine"; }
};

std::unique_ptr<IBackendEmitter> create_llvm_machine_backend();

}  // namespace compiler
}  // namespace devsil
