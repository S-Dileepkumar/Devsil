#pragma once
// HDL-FRONTEND-01 — Slang adapter interface (ADR-003)
// Prototype uses ISlangAdapter as the trait; slang_impl.cc provides the real impl,
// stub_frontend.cc provides a no-op fallback when Slang is unavailable.
// Called by: src/compiler/compiler.cpp, tests/unit/frontend_test.cpp

#include "../core/ir.h"
#include <string>
#include <vector>
#include <memory>

namespace slang {
namespace ast {
class Compilation;
}
}

namespace devsil {
namespace frontend {

class ISlangAdapter {
public:
    virtual ~ISlangAdapter() = default;

    virtual ir::CompileUnit parse(
        const std::vector<std::string>& source_files,
        const std::vector<std::string>& include_paths = {},
        const std::vector<std::string>& defines       = {}
    ) = 0;

    virtual std::string get_version() const = 0;

    /// Get the Slang Compilation object for analysis (dependency tracking, etc.).
    /// Returns nullptr if no compilation has been performed or in stub mode.
    virtual slang::ast::Compilation* get_compilation() = 0;
};

// Factory: returns real impl when Slang linked, else stub.
std::unique_ptr<ISlangAdapter> create_adapter();

}  // namespace frontend
}  // namespace devsil
