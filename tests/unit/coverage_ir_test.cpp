// T-011 Phase 1 — GTest for IR coverage_id + assign_coverage_ids.
// Hand-built IR (no Slang parse). Mirrors tests/unit/ir_test.cpp style.

#include "../src/core/ir.h"
#include <gtest/gtest.h>
#include <cstdint>
#include <memory>
#include <unordered_set>

namespace devsil {
namespace ir {

TEST(CoverageIRTest, StmtHasCoverageIdField) {
    ir::Stmt s;
    EXPECT_EQ(s.coverage_id, 0u);  // default: not tracked
    s.coverage_id = 42;
    EXPECT_EQ(s.coverage_id, 42u);
}

TEST(CoverageIRTest, AssignCoverageIdsAssignsUniqueIds) {
    ir::CompileUnit unit;
    unit.top_module_name = "top";
    auto& mod = unit.modules.emplace("top", ir::IRModule()).first->second;
    mod.name = "top";
    mod.procedural_blocks.push_back(ir::ProceduralBlock());
    mod.procedural_blocks.back().type = ir::BlockType::Initial;
    mod.procedural_blocks.back().body.push_back(std::make_unique<ir::Stmt>());
    mod.procedural_blocks.back().body.back()->kind = ir::StmtKind::Assign;
    mod.procedural_blocks.back().body.back()->target = "top.sig";

    assign_coverage_ids(unit);

    bool all_have_id = true;
    for (auto& [name, m] : unit.modules) {
        for (auto& pb : m.procedural_blocks) {
            for (auto& stmt : pb.body) {
                if (stmt->coverage_id == 0) all_have_id = false;
            }
        }
    }
    EXPECT_TRUE(all_have_id);
}

TEST(CoverageIRTest, CoverageIdsAreUniqueAcrossUnit) {
    ir::CompileUnit unit;
    unit.top_module_name = "top";
    auto& mod = unit.modules.emplace("top", ir::IRModule()).first->second;
    mod.name = "top";
    for (int i = 0; i < 3; ++i) {
        mod.procedural_blocks.push_back(ir::ProceduralBlock());
        mod.procedural_blocks.back().type = ir::BlockType::AlwaysComb;
        mod.procedural_blocks.back().body.push_back(std::make_unique<ir::Stmt>());
        mod.procedural_blocks.back().body.back()->kind = ir::StmtKind::Assign;
        mod.procedural_blocks.back().body.back()->target = "top.s" + std::to_string(i);
    }

    assign_coverage_ids(unit);

    std::unordered_set<uint64_t> ids;
    for (auto& [name, m] : unit.modules) {
        for (auto& pb : m.procedural_blocks) {
            for (auto& stmt : pb.body) {
                ids.insert(stmt->coverage_id);
            }
        }
    }
    EXPECT_EQ(ids.size(), 3u);
    EXPECT_TRUE(ids.count(1u));  // deterministic: top module's blocks first
    EXPECT_TRUE(ids.count(2u));
    EXPECT_TRUE(ids.count(3u));
}

TEST(CoverageIRTest, UnreachableModuleGetsNoId) {
    ir::CompileUnit unit;
    unit.top_module_name = "top";
    auto& top = unit.modules.emplace("top", ir::IRModule()).first->second;
    top.name = "top";
    auto& orphan = unit.modules.emplace("orphan", ir::IRModule()).first->second;
    orphan.name = "orphan";
    orphan.procedural_blocks.push_back(ir::ProceduralBlock());
    orphan.procedural_blocks.back().body.push_back(std::make_unique<ir::Stmt>());
    orphan.procedural_blocks.back().body.back()->target = "orphan.sig";

    assign_coverage_ids(unit);

    EXPECT_EQ(orphan.procedural_blocks.front().body.front()->coverage_id, 0u);
}

}  // namespace ir
}  // namespace devsil
