#pragma once
// CORE-ENGINE-01 — Pluggable analysis checks (center core engine).
// Each IAnalysisCheck transforms a CompileUnit into zero or more findings
// appended to an AnalysisReport. Adding a new check = one class + one register call.
#include "../ir.h"
#include "../analysis.h"

namespace devsil {
namespace engine {

class IAnalysisCheck {
public:
    virtual ~IAnalysisCheck() = default;
    virtual const char* name() const = 0;
    virtual void run(const ir::CompileUnit& unit, ir::AnalysisReport& report) = 0;
};

} // namespace engine
} // namespace devsil