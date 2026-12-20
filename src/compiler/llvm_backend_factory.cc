// COMP-BACKEND-04 — T-009 Phase 1: real-backend factory.
// Compiled ONLY in the LLVM_FOUND branch of src/CMakeLists.txt, so
// create_backend() is defined exactly once per build configuration
// (this file here; stub_backend.cc on the stub path).
#include "backend.h"
#include "llvm_emitter.h"

namespace devsil {
namespace compiler {

std::unique_ptr<IBackendEmitter> create_backend()
{
    return create_llvm_text_backend();
}

}  // namespace compiler
}  // namespace devsil
