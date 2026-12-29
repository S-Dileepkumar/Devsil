// T-024 — Compiled-Kernel Runtime tests (LLVM machine codegen -> .so -> dlopen -> sim)

#include <gtest/gtest.h>
#include "runtime/compiled_kernel.h"
#include "runtime/waveform.h"

#include <filesystem>
#include <memory>

using namespace devsil;

namespace {

ir::Expr make_var(std::string name, int width) {
    ir::Expr e;
    e.kind = ir::ExprKind::VarRef;
    e.width = width;
    e.name = std::move(name);
    return e;
}

ir::Expr make_bin(char op, ir::Expr lhs, ir::Expr rhs, int width) {
    ir::Expr e;
    e.kind = ir::ExprKind::Binary;
    e.width = width;
    e.op = op;
    e.lhs = std::make_unique<ir::Expr>(std::move(lhs));
    e.rhs = std::make_unique<ir::Expr>(std::move(rhs));
    return e;
}

ir::Stmt make_assign(std::string target, ir::Expr val) {
    ir::Stmt s;
    s.kind = ir::StmtKind::Assign;
    s.target = std::move(target);
    s.value = std::make_unique<ir::Expr>(std::move(val));
    return s;
}

ir::CompileUnit make_adder_unit() {
    ir::IRModule mod;
    mod.name = "adder";
    ir::PortDef a; a.name = "a"; a.width = 4; a.direction = ir::PortDef::Input;
    ir::PortDef b; b.name = "b"; b.width = 4; b.direction = ir::PortDef::Input;
    ir::PortDef sum; sum.name = "sum"; sum.width = 5; sum.direction = ir::PortDef::Output;
    mod.ports = {a, b, sum};

    ir::ProceduralBlock blk;
    blk.type = ir::BlockType::AlwaysComb;
    blk.body.push_back(std::make_unique<ir::Stmt>(
        make_assign("sum", make_bin('+', make_var("a", 4), make_var("b", 4), 4))));
    mod.procedural_blocks.push_back(std::move(blk));

    ir::CompileUnit unit;
    unit.id = "compiled_kernel_adder_test";
    unit.top_module_name = "adder";
    unit.modules.emplace("adder", std::move(mod));
    return unit;
}

}  // namespace

TEST(CompiledKernelTest, ExecutesAdderAndEmitsWaveform) {
    auto writer = runtime::create_waveform_writer(runtime::WaveformFormat::Vcd);
    auto sim = runtime::create_compiled_simulator(writer.get(), 2);
    ASSERT_NE(sim, nullptr);

    ir::CompileUnit unit = make_adder_unit();
    sim->initialize(unit, "adder");

    runtime::SimConfig cfg;
    cfg.top_module = "adder";
    cfg.source_file = "/tmp/devsil_compiled_adder.sv";
    cfg.sim_duration_ns = 10;

    auto res = sim->run(cfg);
    EXPECT_EQ(res.status, runtime::SimResult::Status::Pass);
    EXPECT_GE(res.delta_cycles_exercised, 1u);
    EXPECT_EQ(res.vcd_path, "/tmp/devsil_compiled_adder.vcd");
    EXPECT_TRUE(std::filesystem::exists(res.vcd_path));
    std::filesystem::remove(res.vcd_path);
}

TEST(CompiledKernelTest, SequentialAlwaysFfPosedgeCounter) {
    ir::IRModule mod;
    mod.name = "seq_cnt";
    ir::PortDef clk; clk.name = "clk"; clk.width = 1; clk.direction = ir::PortDef::Input;
    ir::PortDef q;   q.name = "q";     q.width = 4;   q.direction = ir::PortDef::Output;
    mod.ports = {clk, q};

    ir::ProceduralBlock ff;
    ff.type = ir::BlockType::AlwaysFF;
    ff.events.push_back({"clk", ir::Edge::Pos});
    ir::Expr one;
    one.kind = ir::ExprKind::Const;
    one.width = 4;
    one.const_val = 1;
    ir::Stmt inc;
    inc.kind = ir::StmtKind::NBA;
    inc.target = "q";
    inc.value = std::make_unique<ir::Expr>(make_bin('+', make_var("q", 4), std::move(one), 4));
    ff.body.push_back(std::make_unique<ir::Stmt>(std::move(inc)));
    mod.procedural_blocks.push_back(std::move(ff));

    ir::CompileUnit unit;
    unit.id = "compiled_seq_cnt_test";
    unit.top_module_name = "seq_cnt";
    unit.modules.emplace("seq_cnt", std::move(mod));

    auto writer = runtime::create_waveform_writer(runtime::WaveformFormat::Vcd);
    auto sim = runtime::create_compiled_simulator(writer.get(), 2);
    ASSERT_NE(sim, nullptr);
    sim->initialize(unit, "seq_cnt");

    runtime::SimConfig cfg;
    cfg.top_module = "seq_cnt";
    cfg.clock_port = "clk";
    cfg.source_file = "/tmp/devsil_compiled_seq_cnt.sv";
    cfg.sim_duration_ns = 10;

    auto res = sim->run(cfg);
    EXPECT_EQ(res.status, runtime::SimResult::Status::Pass);
    EXPECT_GE(res.total_events_processed, 2u);
    std::filesystem::remove(res.vcd_path);
}
