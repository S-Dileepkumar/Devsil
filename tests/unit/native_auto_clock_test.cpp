// T-P0 — GTest for NativeSimEngine auto-clock driver (MISSION_T-P0, item 6).
// Testbench-less clocked specimen: SimConfig.clock_port set, no external driver.
// The engine must synthesize a square wave on the clock port and run the full
// simulation (regression guard for the "0 ns exit" bug where a clocked DUT
// produced no activity and the loop stopped at t=0).
//
// Hand-built IR (no Slang parse needed); mirrors native_engine_test.cpp helpers.

#include "../src/runtime/engine.h"
#include "../src/runtime/waveform.h"
#include "../src/core/ir.h"
#include <gtest/gtest.h>
#include <memory>
#include <string>
#include <vector>
#include <map>

namespace devsil {
namespace runtime {

// Records waveform events so the test can inspect the DUT's driven output.
class TestWaveformWriter : public IWaveformWriter {
public:
    struct RecordedEvent {
        uint64_t timestamp_ns;
        std::string signal_hierarchical_name;
        std::string value;
    };

    bool open(const std::string& filepath) override { file_ = filepath; return true; }
    void write_header(const std::vector<std::string>& s) override { (void)s; }
    void write_event(const WaveformEvent& e) override {
        events_.push_back({e.timestamp_ns, e.signal_hierarchical_name, e.value});
    }
    void write_events(const std::vector<WaveformEvent>& es) override {
        for (const auto& e : es) write_event(e);
    }
    bool close() override { return true; }

    std::string file_;
    std::vector<RecordedEvent> events_;
};

static std::unique_ptr<ir::Expr> make_const(uint64_t val, int width = 1) {
    auto e = std::make_unique<ir::Expr>();
    e->kind = ir::ExprKind::Const;
    e->width = width;
    e->const_val = val;
    return e;
}
static std::unique_ptr<ir::Expr> make_var(const std::string& name, int width = 1) {
    auto e = std::make_unique<ir::Expr>();
    e->kind = ir::ExprKind::VarRef;
    e->width = width;
    e->name = name;
    return e;
}
static std::unique_ptr<ir::Expr> make_binary(char op,
                                              std::unique_ptr<ir::Expr> l,
                                              std::unique_ptr<ir::Expr> r,
                                              int width) {
    auto e = std::make_unique<ir::Expr>();
    e->kind = ir::ExprKind::Binary;
    e->width = width;
    e->op = op;
    e->lhs = std::move(l);
    e->rhs = std::move(r);
    return e;
}
static std::unique_ptr<ir::Stmt> make_assign(const std::string& target,
                                              std::unique_ptr<ir::Expr> value) {
    auto s = std::make_unique<ir::Stmt>();
    s->kind = ir::StmtKind::Assign;
    s->target = target;
    s->value = std::move(value);
    return s;
}
static std::unique_ptr<ir::Stmt> make_nba(const std::string& target,
                                          std::unique_ptr<ir::Expr> value) {
    auto s = std::make_unique<ir::Stmt>();
    s->kind = ir::StmtKind::NBA;
    s->target = target;
    s->value = std::move(value);
    return s;
}

TEST(NativeAutoClockTest, ClockedSpecimenRunsFullDuration) {
    // always_ff @(posedge clk): count <= count + 1;  (no external clk driver)
    ir::ProceduralBlock init;
    init.type = ir::BlockType::Initial;
    init.sensitivity_list = {};
    init.body_ir = "init_block";
    {
        std::vector<std::unique_ptr<ir::Stmt>> body;
        body.push_back(make_assign("top.clk", make_const(0, 1)));
        body.push_back(make_assign("top.count", make_const(0, 4)));
        init.body = std::move(body);
    }

    ir::ProceduralBlock ff;
    ff.type = ir::BlockType::AlwaysFF;
    ff.sensitivity_list = {"posedge clk"};
    ff.body_ir = "always_ff_block";
    {
        std::vector<std::unique_ptr<ir::Stmt>> body;
        body.push_back(make_nba("top.count",
            make_binary('+', make_var("top.count", 4), make_const(1, 4), 4)));
        ff.body = std::move(body);
    }

    ir::IRModule mod;
    mod.name = "top";
    mod.signals = {
        {"clk", ir::DataType::Logic, 1, "", false},
        {"count", ir::DataType::Logic, 4, "", false},
    };
    mod.ports = {};
    std::vector<ir::ProceduralBlock> pbs;
    pbs.push_back(std::move(init));
    pbs.push_back(std::move(ff));
    mod.procedural_blocks = std::move(pbs);

    ir::CompileUnit unit;
    unit.top_module_name = "top";
    unit.modules.emplace("top", std::move(mod));

    TestWaveformWriter writer;
    auto sim = create_native_simulator(&writer);
    ASSERT_NE(sim, nullptr);
    sim->initialize(unit, "top");

    SimConfig cfg;
    cfg.sim_duration_ns = 100;
    cfg.source_file = "";
    cfg.top_module = "top";
    cfg.clock_port = "clk";   // <-- auto-clock enabled; no external driver

    SimResult result = sim->run(cfg);

    // The DUT must actually run: not a 0 ns exit.
    EXPECT_EQ(result.status, SimResult::Status::Pass)
        << "clocked specimen should pass (auto-clock driving it)";

    // Core T-P0 regression: simulation reaches the full duration.
    EXPECT_EQ(result.final_time_ns, cfg.sim_duration_ns)
        << "auto-clock events must drive the loop to sim_duration_ns, not exit at t=0";

    // The auto-clock actually reached the DUT: count left 0 on at least one posedge.
    uint64_t final_count_ns = 0;
    std::string final_count_val = "b0000";
    for (const auto& e : writer.events_) {
        if (e.signal_hierarchical_name == "top.count") {
            final_count_ns = e.timestamp_ns;
            final_count_val = e.value;
        }
    }
    EXPECT_NE(final_count_val, "b0000")
        << "count should increment on auto-clock posedges (got " << final_count_val << ")";
    (void)final_count_ns;
}

} // namespace runtime
} // namespace devsil
