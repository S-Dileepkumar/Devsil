// HDL-FRONTEND-01 — Stub adapter (fallback when Slang not linked)
// Returns empty parse results; used for interface validation only.

#include "adapter.h"
#include "../core/ir.h"

namespace devsil {
namespace frontend {

class StubAdapter : public ISlangAdapter {
public:
    ir::CompileUnit parse(
        const std::vector<std::string>& /*source_files*/,
        const std::vector<std::string>& /*include_paths*/,
        const std::vector<std::string>& /*defines*/
    ) override {
        return ir::CompileUnit{};
    }

    std::string get_version() const override { return "stub"; }

    slang::ast::Compilation* get_compilation() override { return nullptr; }
};

std::unique_ptr<ISlangAdapter> create_adapter() {
    return std::make_unique<StubAdapter>();
}

}  // namespace frontend
}  // namespace devsil
