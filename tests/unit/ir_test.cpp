// HDL-IR-01 — Unit tests for IR data structures
#include "../src/core/ir.h"
#include <gtest/gtest.h>

TEST(IrTest, SignalDefDefault) {
    devsil::ir::SignalDef sig;
    EXPECT_EQ(sig.type, devsil::ir::DataType::Logic);
    EXPECT_EQ(sig.width, -1);
    EXPECT_FALSE(sig.is_const);
}

TEST(IrTest, PortDefDirections) {
    devsil::ir::PortDef p1, p2, p3;
    p1.direction = devsil::ir::PortDef::Input;
    p2.direction = devsil::ir::PortDef::Output;
    p3.direction = devsil::ir::PortDef::Inout;
    EXPECT_NE(p1.direction, p2.direction);
}

TEST(IrTest, ModuleHierarchyTraversal) {
    devsil::ir::IRModule top;
    top.name = "top";
    top.def_loc.file = "test.sv";

    devsil::ir::IRModule child;
    child.name = "child";
    top.child_modules["inst_child"] = &child;

    int count = 0;
    traverse_depth_first(top, [&](const devsil::ir::IRModule& m) {
        ++count;
    });
    EXPECT_EQ(count, 2);
}

TEST(IrTest, CompileUnitId) {
    devsil::ir::CompileUnit unit;
    unit.id = "slang-compiled";
    EXPECT_EQ(unit.id, "slang-compiled");
}