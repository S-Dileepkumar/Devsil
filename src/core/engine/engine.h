#pragma once
#include "check.h"
#include <vector>
#include <memory>

namespace devsil {
namespace engine {

class AnalysisEngine {
public:
    void register_check(std::unique_ptr<IAnalysisCheck> check);
    ir::AnalysisReport run(const ir::CompileUnit& unit);
private:
    std::vector<std::unique_ptr<IAnalysisCheck>> checks_;
};

std::unique_ptr<AnalysisEngine> create_default_engine();

} // namespace engine
} // namespace devsil