#pragma once
// COMP-BACKEND-01 — LLVM emitter interface (component_architecture.md §5)
// Prototype stub returns placeholder paths when LLVM is not available.
// Called by: src/main.cpp (CLI orchestrator), tests/unit/compiler_test.cpp

#include "../core/ir.h"
#include <string>
#include <vector>
#include <memory>
#include <chrono>

namespace devsil {
namespace compiler {

struct CompileOptions {
    std::string target_triple = "x86_64-pc-linux-gnu";
    int opt_level           = 1;  // 0-3
    std::string mode        = "quick";
    bool enable_debug       = false;
    std::string compat_mode = "";  // "" | "verilator"
};

struct CompileRequest {
    ir::CompileUnit ir;
    CompileOptions options;
    std::string workdir;
};

struct CompileResponse {
    enum class Status { Success, Failed, CacheHit, NotImplemented };
    Status status            = Status::NotImplemented;
    std::string object_file;
    std::string so_file;
    std::vector<ir::Diagnostic> diagnostics;
    double elapsed_ms = 0.0;
};

class IBackendEmitter {
public:
    virtual ~IBackendEmitter() = default;
    virtual CompileResponse compile(const CompileRequest& req) = 0;
    virtual std::string get_backend_name() const = 0;
};

std::unique_ptr<IBackendEmitter> create_backend();

}  // namespace compiler
}  // namespace devsil
