// T-025 — 4-State X/Z Propagation, AlwaysLatch, and Case/For SV Operators Tests

#include <gtest/gtest.h>
#include "core/ir.h"
#include "frontend/adapter.h"
#include "runtime/engine.h"
#include "runtime/waveform.h"

#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

using namespace devsil;

namespace {

class RecordingWriter : public runtime::IWaveformWriter {
public:
    bool open(const std::string&) override { return true; }
    void write_header(const std::vector<std::string>&) override {}
    void write_event(const runtime::WaveformEvent& e) override { events.push_back(e); }
    void write_events(const std::vector<runtime::WaveformEvent>& evs) override {
        for (const auto& e : evs) events.push_back(e);
    }
    bool close() override { return true; }
    std::vector<runtime::WaveformEvent> events;
};

ir::Expr make_var(std::string name, int width) {
    ir::Expr e;
    e.kind = ir::ExprKind::VarRef;
    e.width = width;
    e.name = std::move(name);
    return e;
}

ir::Expr make_const(uint64_t v, int width) {
    ir::Expr e;
    e.kind = ir::ExprKind::Const;
    e.width = width;
    e.const_val = v;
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

}  // namespace

TEST(SvOperators4StateTest, FourStateAndOrXPropagation) {
    // a is uninitialized (X under --4state); b = 0, c = 1
    // out_and0 = a & b -> 0 (0 dominates X)
    // out_and1 = a & c -> x (X propagates)
    // out_or1  = a | c -> 1 (1 dominates X)
    ir::IRModule mod;
    mod.name = "top";
    mod.signals = {
        {"a", ir::DataType::Logic, 1, "", false},
        {"b", ir::DataType::Logic, 1, "", false},
        {"c", ir::DataType::Logic, 1, "", false},
        {"out_and0", ir::DataType::Logic, 1, "", false},
        {"out_and1", ir::DataType::Logic, 1, "", false},
        {"out_or1", ir::DataType::Logic, 1, "", false}
    };

    ir::ProceduralBlock init;
    init.type = ir::BlockType::Initial;
    init.body_ir = "init_4state";
    init.body.push_back(std::make_unique<ir::Stmt>(make_assign("top.b", make_const(0, 1))));
    init.body.push_back(std::make_unique<ir::Stmt>(make_assign("top.c", make_const(1, 1))));

    ir::ProceduralBlock comb;
    comb.type = ir::BlockType::AlwaysComb;
    comb.body_ir = "comb_4state";
    comb.body.push_back(std::make_unique<ir::Stmt>(
        make_assign("top.out_and0", make_bin('&', make_var("top.a", 1), make_var("top.b", 1), 1))));
    comb.body.push_back(std::make_unique<ir::Stmt>(
        make_assign("top.out_and1", make_bin('&', make_var("top.a", 1), make_var("top.c", 1), 1))));
    comb.body.push_back(std::make_unique<ir::Stmt>(
        make_assign("top.out_or1", make_bin('|', make_var("top.a", 1), make_var("top.c", 1), 1))));

    mod.procedural_blocks.push_back(std::move(init));
    mod.procedural_blocks.push_back(std::move(comb));

    ir::CompileUnit unit;
    unit.top_module_name = "top";
    unit.modules.emplace("top", std::move(mod));

    RecordingWriter writer;
    auto sim = runtime::create_native_simulator(&writer);
    ASSERT_NE(sim, nullptr);
    sim->initialize(unit, "top");

    runtime::SimConfig cfg;
    cfg.top_module = "top";
    cfg.sim_duration_ns = 10;
    cfg.enable_4state = true;
    auto res = sim->run(cfg);
    EXPECT_EQ(res.status, runtime::SimResult::Status::Pass);

    auto last_val = [&](const std::string& sig) -> std::string {
        std::string v;
        for (const auto& ev : writer.events) {
            if (ev.signal_hierarchical_name == sig) v = ev.value;
        }
        return v;
    };
    EXPECT_EQ(last_val("top.out_and0"), "0");
    EXPECT_EQ(last_val("top.out_and1"), "x");
    EXPECT_EQ(last_val("top.out_or1"), "1");
}

TEST(SvOperators4StateTest, CaseStatementAndAlwaysLatchLowering) {
    auto parser = frontend::create_adapter();
    if (parser->get_version() == "stub") {
        GTEST_SKIP() << "Stub frontend active (Slang not installed)";
    }

    const std::string sv_path = "/tmp/devsil_case_latch_test.sv";
    {
        std::ofstream out(sv_path);
        out << "module case_latch_mod(input logic [1:0] sel, input logic en, output logic [3:0] y, output logic q);\n"
            << "  always_comb begin\n"
            << "    case (sel)\n"
            << "      2'b00: y = 4'd1;\n"
            << "      2'b01: y = 4'd5;\n"
            << "      default: y = 4'd9;\n"
            << "    endcase\n"
            << "  end\n"
            << "  always_latch begin\n"
            << "    if (en) q = 1'b1;\n"
            << "  end\n"
            << "endmodule\n";
    }

    ir::CompileUnit unit = parser->parse({sv_path});
    std::filesystem::remove(sv_path);
    ASSERT_EQ(unit.top_module_name, "case_latch_mod");

    RecordingWriter writer;
    auto sim = runtime::create_native_simulator(&writer);
    sim->initialize(unit, "case_latch_mod");

    runtime::SimConfig cfg;
    cfg.top_module = "case_latch_mod";
    cfg.sim_duration_ns = 10;
    auto res = sim->run(cfg);
    EXPECT_EQ(res.status, runtime::SimResult::Status::Pass);

    // sel defaults to 0 -> case 2'b00 -> y = 4'd1 ("b0001")
    std::string y_val;
    for (const auto& ev : writer.events) {
        if (ev.signal_hierarchical_name == "case_latch_mod.y") y_val = ev.value;
    }
    EXPECT_EQ(y_val, "b0001");
}
