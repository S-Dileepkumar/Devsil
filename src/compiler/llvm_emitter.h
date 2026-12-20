#pragma once
// COMP-BACKEND-03 — T-009 Phase 1: RTL IR → LLVM IR *text* emitter.
// Emits valid .ll text with no LLVM linkage (zero toolchain dependency).
// Machine-code lowering (O0/O1/O3, JIT) lands in Phase 2/3 behind
// DEV_SIL_BACKEND_REAL.
// Called by: src/compiler/llvm_backend_factory.cc, tests/unit/llvm_emitter_test.cpp

#include "backend.h"
#include <memory>

namespace devsil {
namespace compiler {

class LlvmTextEmitter final : public IBackendEmitter {
public:
    CompileResponse compile(const CompileRequest& req) override;
    std::string get_backend_name() const override { return "llvm-text"; }
};

// Factory so the real-backend target and unit tests share one definition.
std::unique_ptr<IBackendEmitter> create_llvm_text_backend();

}  // namespace compiler
}  // namespace devsil
