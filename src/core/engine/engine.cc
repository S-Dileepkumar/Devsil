#include "engine.h"

namespace devsil {
namespace engine {

void AnalysisEngine::register_check(std::unique_ptr<IAnalysisCheck> check) {
    checks_.push_back(std::move(check));
}

ir::AnalysisReport AnalysisEngine::run(const ir::CompileUnit& unit) {
    ir::AnalysisReport report;
    report.total_modules = static_cast<int>(unit.modules.size());
    for (const auto& c : checks_)
        c->run(unit, report);
    return report;
}

} // namespace engine
} // namespace devsil