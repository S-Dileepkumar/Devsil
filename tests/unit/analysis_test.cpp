// ANALYSIS-01 — Unit tests for structural analysis
#include "../../src/core/analysis.h"
#include <gtest/gtest.h>

TEST(AnalysisTest, OrphanSignalDetected) {
    devsil::ir::CompileUnit unit;
    devsil::ir::IRModule m;
    m.name = "top";
    m.signals.push_back({"used_sig", devsil::ir::DataType::Logic, 1, "", false});
    m.signals.push_back({"orphan_sig", devsil::ir::DataType::Logic, 1, "", false});
    devsil::ir::ProceduralBlock pb;
    pb.body_ir = "used_sig";  // references only used_sig
    m.procedural_blocks.push_back(std::move(pb));
    unit.modules.emplace("top", std::move(m));

    auto r = devsil::ir::analyze(unit);
    EXPECT_EQ(r.total_modules, 1);
    EXPECT_EQ(r.orphan_signals.size(), 1);
    EXPECT_TRUE(r.orphan_signals[0].find("orphan_sig") != std::string::npos);
}

TEST(AnalysisTest, UnboundPortDetected) {
    devsil::ir::CompileUnit unit;
    devsil::ir::IRModule m;
    m.name = "top";
    devsil::ir::InstanceDef inst;
    inst.name = "u_child";
    inst.module_ref = "child";
    inst.port_bindings["clk"] = "clk";
    inst.port_bindings["rst"] = "";  // unbound
    m.instances.push_back(std::move(inst));
    unit.modules.emplace("top", std::move(m));

    auto r = devsil::ir::analyze(unit);
    EXPECT_EQ(r.unbound_instance_ports, 1);
}

TEST(AnalysisTest, DuplicateSignalDetected) {
    devsil::ir::CompileUnit unit;
    devsil::ir::IRModule m;
    m.name = "top";
    m.signals.push_back({"sig", devsil::ir::DataType::Logic, 1, "", false});
    m.signals.push_back({"sig", devsil::ir::DataType::Logic, 1, "", false});
    m.ports.push_back({"sig", devsil::ir::DataType::Logic, 1, devsil::ir::PortDef::Input});  // port: not orphan
    unit.modules.emplace("top", std::move(m));

    auto r = devsil::ir::analyze(unit);
    EXPECT_EQ(r.duplicate_signals, 1);
    EXPECT_TRUE(r.orphan_signals.empty());
}