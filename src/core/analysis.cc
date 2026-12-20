// ANALYSIS-01 — Structural analysis over a CompileUnit (now backed by engine).
#include "analysis.h"
#include "engine/engine.h"

namespace devsil {
namespace ir {

AnalysisReport analyze(const CompileUnit& unit) {
    auto engine = engine::create_default_engine();
    return engine->run(unit);
}

}  // namespace ir
}  // namespace devsil