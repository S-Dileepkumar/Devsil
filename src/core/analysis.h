// ANALYSIS-01 — Structural analysis over a CompileUnit.
// Detects: duplicate signal names, orphan signals (declared, never referenced),
// unbound instance ports. Called by: src/main.cpp, tests/unit/analysis_test.cpp

#pragma once
#include "ir.h"
#include <unordered_set>
#include <vector>

namespace devsil {
namespace ir {

struct AnalysisReport {
    int duplicate_signals = 0;
    std::vector<std::string> orphan_signals;      // declared but unreferenced
    int unbound_instance_ports = 0;               // port bindings with empty value
    int total_modules = 0;
};

AnalysisReport analyze(const CompileUnit& unit);

}  // namespace ir
}  // namespace devsil
