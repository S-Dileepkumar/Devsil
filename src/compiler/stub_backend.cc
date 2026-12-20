// COMP-BACKEND-01 — Stub emitter (fallback when LLVM not linked)
// Returns NotImplemented; used for interface validation only.

#include "backend.h"
#include <chrono>

namespace devsil {
namespace compiler {

class StubEmitter : public IBackendEmitter {
public:
    CompileResponse compile(const CompileRequest& req) override {
        (void)req;
        CompileResponse resp;
        resp.status = CompileResponse::Status::NotImplemented;
        return resp;
    }

    std::string get_backend_name() const override { return "stub"; }
};

std::unique_ptr<IBackendEmitter> create_backend() {
    return std::make_unique<StubEmitter>();
}

}  // namespace compiler
}  // namespace devsil
