// SIM-NATIVE-03 — GTest for Interactive CLI (T-013)
// Tests the REPL commands: print, force, step, continue, pause, help

#include "../src/runtime/engine.h"
#include "../src/runtime/waveform.h"
#include "../src/runtime/vcd_writer.cc"
#include "../src/core/ir.h"
#include <gtest/gtest.h>
#include <memory>
#include <string>
#include <vector>
#include <map>
#include <sstream>
#include <iostream>

namespace devsil {
namespace runtime {

// Minimal IWaveformWriter that records events for assertions.
class TestWaveformWriter : public IWaveformWriter {
public:
    struct RecordedEvent {
        uint64_t timestamp_ns;
        std::string signal_hierarchical_name;
        std::string value;
    };

    bool open(const std::string& filepath) override {
        file_ = filepath;
        return true;
    }
    void write_header(const std::vector<std::string>& signal_declarations) override {
        (void)signal_declarations;
    }
    void write_event(const WaveformEvent& event) override {
        events_.push_back({event.timestamp_ns, event.signal_hierarchical_name, event.value});
    }
    void write_events(const std::vector<WaveformEvent>& events) override {
        for (const auto& e : events) write_event(e);
    }
    bool close() override { return true; }

    std::string file_;
    std::vector<RecordedEvent> events_;
};

// Helper: make a SimConfig for hand-built tests.
static SimConfig ir_test_config(uint64_t duration_ns = 10) {
    SimConfig cfg;
    cfg.sim_duration_ns = duration_ns;
    cfg.source_file = "";
    cfg.top_module = "top";
    cfg.clock_port = "";
    return cfg;
}

// ----- IR construction helpers -----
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

static std::unique_ptr<ir::Expr> make_binary(char op, std::unique_ptr<ir::Expr> lhs, std::unique_ptr<ir::Expr> rhs, int width) {
    auto e = std::make_unique<ir::Expr>();
    e->kind = ir::ExprKind::Binary;
    e->width = width;
    e->op = op;
    e->lhs = std::move(lhs);
    e->rhs = std::move(rhs);
    return e;
}

static std::unique_ptr<ir::Stmt> make_assign(const std::string& target, std::unique_ptr<ir::Expr> value) {
    auto s = std::make_unique<ir::Stmt>();
    s->kind = ir::StmtKind::Assign;
    s->target = target;
    s->value = std::move(value);
    return s;
}

static std::unique_ptr<ir::Stmt> make_nba(const std::string& target, std::unique_ptr<ir::Expr> value) {
    auto s = std::make_unique<ir::Stmt>();
    s->kind = ir::StmtKind::NBA;
    s->target = target;
    s->value = std::move(value);
    return s;
}

static ir::ProceduralBlock make_initial_block(const std::string& name,
                                             std::vector<std::unique_ptr<ir::Stmt>> body) {
    ir::ProceduralBlock pb;
    pb.type = ir::BlockType::Initial;
    pb.sensitivity_list = {};
    pb.body_ir = name;
    pb.body = std::move(body);
    return pb;
}

static ir::ProceduralBlock make_always_comb_block(const std::string& name,
                                                 const std::vector<std::string>& sensitivity,
                                                 std::vector<std::unique_ptr<ir::Stmt>> body) {
    ir::ProceduralBlock pb;
    pb.type = ir::BlockType::AlwaysComb;
    pb.sensitivity_list = sensitivity;
    pb.body_ir = name;
    pb.body = std::move(body);
    return pb;
}

static ir::ProceduralBlock make_always_ff_block(const std::string& name,
                                               const std::vector<std::string>& sensitivity,
                                               std::vector<std::unique_ptr<ir::Stmt>> body) {
    ir::ProceduralBlock pb;
    pb.type = ir::BlockType::AlwaysFF;
    pb.sensitivity_list = sensitivity;
    pb.body_ir = name;
    pb.body = std::move(body);
    return pb;
}

static ir::IRModule make_module(const std::string& name,
                                const std::vector<ir::SignalDef>& signals,
                                const std::vector<ir::PortDef>& ports,
                                std::vector<ir::ProceduralBlock>&& procedural_blocks) {
    ir::IRModule mod;
    mod.name = name;
    mod.signals = signals;
    mod.ports = ports;
    mod.procedural_blocks = std::move(procedural_blocks);
    return mod;
}

static ir::CompileUnit make_compile_unit(const std::string& top_name, ir::IRModule mod) {
    ir::CompileUnit unit;
    unit.top_module_name = top_name;
    unit.modules.emplace(top_name, std::move(mod));
    return unit;
}

template<typename... Args>
static std::vector<std::unique_ptr<ir::Stmt>> make_stmt_vec(Args&&... args) {
    std::vector<std::unique_ptr<ir::Stmt>> v;
    v.reserve(sizeof...(Args));
    (v.emplace_back(std::move(args)), ...);
    return v;
}

template<typename... Args>
static std::vector<ir::ProceduralBlock> make_pb_vec(Args&&... args) {
    std::vector<ir::ProceduralBlock> vec;
    vec.reserve(sizeof...(Args));
    (vec.emplace_back(std::move(args)), ...);
    return vec;
}

// ========================================================================
// TEST 1: CLI print command - inspect signal value
// ========================================================================
TEST(InteractiveCLITest, PrintSignal) {
    ir::ProceduralBlock init = make_initial_block("init_block", make_stmt_vec(
        make_assign("top.sig", make_const(0xAB, 8))
    ));

    ir::IRModule mod = make_module("top",
        { {"sig", ir::DataType::Logic, 8, "", false} },
        {},
        make_pb_vec(std::move(init))
    );

    ir::CompileUnit unit = make_compile_unit("top", std::move(mod));

    TestWaveformWriter writer;
    auto sim = create_native_simulator(&writer);
    ASSERT_NE(sim, nullptr);

    sim->initialize(unit, "top");
    sim->run(ir_test_config(10));

    // Test print command on existing signal
    std::ostringstream captured_out;
    auto old_buf = std::cout.rdbuf(captured_out.rdbuf());
    bool paused = sim->handle_cli_command("print top.sig");
    std::cout.rdbuf(old_buf);

    EXPECT_TRUE(paused) << "print command should return true (engine stays paused)";
    EXPECT_NE(captured_out.str().find("top.sig"), std::string::npos);
    EXPECT_NE(captured_out.str().find("171"), std::string::npos); // 0xAB = 171
}

// ========================================================================
// TEST 2: CLI print command - unknown signal
// ========================================================================
TEST(InteractiveCLITest, PrintUnknownSignal) {
    ir::ProceduralBlock init = make_initial_block("init_block", make_stmt_vec(
        make_assign("top.sig", make_const(1, 1))
    ));

    ir::IRModule mod = make_module("top",
        { {"sig", ir::DataType::Logic, 1, "", false} },
        {},
        make_pb_vec(std::move(init))
    );

    ir::CompileUnit unit = make_compile_unit("top", std::move(mod));

    TestWaveformWriter writer;
    auto sim = create_native_simulator(&writer);
    ASSERT_NE(sim, nullptr);

    sim->initialize(unit, "top");
    sim->run(ir_test_config(10));

    std::ostringstream captured_out;
    auto old_buf = std::cout.rdbuf(captured_out.rdbuf());
    bool paused = sim->handle_cli_command("print top.unknown_signal");
    std::cout.rdbuf(old_buf);

    EXPECT_TRUE(paused);
    EXPECT_NE(captured_out.str().find("Signal not found"), std::string::npos);
}

// ========================================================================
// TEST 3: CLI force command - force signal value
// ========================================================================
TEST(InteractiveCLITest, ForceSignal) {
    ir::ProceduralBlock init = make_initial_block("init_block", make_stmt_vec(
        make_assign("top.sig", make_const(0, 1))
    ));

    ir::IRModule mod = make_module("top",
        { {"sig", ir::DataType::Logic, 1, "", false} },
        {},
        make_pb_vec(std::move(init))
    );

    ir::CompileUnit unit = make_compile_unit("top", std::move(mod));

    TestWaveformWriter writer;
    auto sim = create_native_simulator(&writer);
    ASSERT_NE(sim, nullptr);

    sim->initialize(unit, "top");
    sim->run(ir_test_config(10));

    // Force signal to 1
    std::ostringstream captured_out;
    auto old_buf = std::cout.rdbuf(captured_out.rdbuf());
    bool paused = sim->handle_cli_command("force top.sig 1");
    std::cout.rdbuf(old_buf);

    EXPECT_TRUE(paused);
    EXPECT_NE(captured_out.str().find("Forced top.sig = 1"), std::string::npos);

    // Verify the signal value was actually changed
    std::ostringstream captured_out2;
    auto old_buf2 = std::cout.rdbuf(captured_out2.rdbuf());
    sim->handle_cli_command("print top.sig");
    std::cout.rdbuf(old_buf2);

    EXPECT_NE(captured_out2.str().find("1"), std::string::npos);
}

// ========================================================================
// TEST 4: CLI force command - unknown signal
// ========================================================================
TEST(InteractiveCLITest, ForceUnknownSignal) {
    ir::ProceduralBlock init = make_initial_block("init_block", make_stmt_vec(
        make_assign("top.sig", make_const(0, 1))
    ));

    ir::IRModule mod = make_module("top",
        { {"sig", ir::DataType::Logic, 1, "", false} },
        {},
        make_pb_vec(std::move(init))
    );

    ir::CompileUnit unit = make_compile_unit("top", std::move(mod));

    TestWaveformWriter writer;
    auto sim = create_native_simulator(&writer);
    ASSERT_NE(sim, nullptr);

    sim->initialize(unit, "top");
    sim->run(ir_test_config(10));

    std::ostringstream captured_out;
    auto old_buf = std::cout.rdbuf(captured_out.rdbuf());
    bool paused = sim->handle_cli_command("force top.unknown 1");
    std::cout.rdbuf(old_buf);

    EXPECT_TRUE(paused);
    EXPECT_NE(captured_out.str().find("Signal not found"), std::string::npos);
}

// ========================================================================
// TEST 5: CLI force command - invalid syntax
// ========================================================================
TEST(InteractiveCLITest, ForceInvalidSyntax) {
    ir::ProceduralBlock init = make_initial_block("init_block", make_stmt_vec(
        make_assign("top.sig", make_const(0, 1))
    ));

    ir::IRModule mod = make_module("top",
        { {"sig", ir::DataType::Logic, 1, "", false} },
        {},
        make_pb_vec(std::move(init))
    );

    ir::CompileUnit unit = make_compile_unit("top", std::move(mod));

    TestWaveformWriter writer;
    auto sim = create_native_simulator(&writer);
    ASSERT_NE(sim, nullptr);

    sim->initialize(unit, "top");
    sim->run(ir_test_config(10));

    std::ostringstream captured_out;
    auto old_buf = std::cout.rdbuf(captured_out.rdbuf());
    bool paused = sim->handle_cli_command("force top.sig");  // missing value
    std::cout.rdbuf(old_buf);

    EXPECT_TRUE(paused);
    EXPECT_NE(captured_out.str().find("Usage: force <signal> <value>"), std::string::npos);
}

// ========================================================================
// TEST 6: CLI step command - advance one time step
// ========================================================================
TEST(InteractiveCLITest, StepCommand) {
    ir::ProceduralBlock init = make_initial_block("init_block", make_stmt_vec(
        make_assign("top.clk", make_const(0, 1)),
        make_assign("top.count", make_const(0, 4)),
        make_assign("top.clk", make_const(1, 1))  // posedge
    ));

    ir::ProceduralBlock ff = make_always_ff_block("always_ff_block", {"posedge clk"}, make_stmt_vec(
        make_nba("top.count", make_binary('+', make_var("top.count", 4), make_const(1, 4), 4))
    ));

    ir::IRModule mod = make_module("top",
        { {"clk", ir::DataType::Logic, 1, ""},
          {"count", ir::DataType::Logic, 4, ""} },
        {},
        make_pb_vec(std::move(init), std::move(ff))
    );

    ir::CompileUnit unit = make_compile_unit("top", std::move(mod));

    TestWaveformWriter writer;
    auto sim = create_native_simulator(&writer);
    ASSERT_NE(sim, nullptr);

    sim->initialize(unit, "top");
    sim->run(ir_test_config(10));

    // Initial count should be 1 (posedge at time 0)
    std::ostringstream captured_out;
    auto old_buf = std::cout.rdbuf(captured_out.rdbuf());
    sim->handle_cli_command("print top.count");
    std::cout.rdbuf(old_buf);
    EXPECT_NE(captured_out.str().find("top.count = 1"), std::string::npos);

    // Step command
    std::ostringstream captured_out2;
    auto old_buf2 = std::cout.rdbuf(captured_out2.rdbuf());
    bool paused = sim->handle_cli_command("step");
    std::cout.rdbuf(old_buf2);

    EXPECT_TRUE(paused);
    EXPECT_NE(captured_out2.str().find("Stepped to"), std::string::npos);
}

// ========================================================================
// TEST 7: CLI continue command - resume simulation
// ========================================================================
TEST(InteractiveCLITest, ContinueCommand) {
    ir::ProceduralBlock init = make_initial_block("init_block", make_stmt_vec(
        make_assign("top.sig", make_const(1, 1))
    ));

    ir::IRModule mod = make_module("top",
        { {"sig", ir::DataType::Logic, 1, "", false} },
        {},
        make_pb_vec(std::move(init))
    );

    ir::CompileUnit unit = make_compile_unit("top", std::move(mod));

    TestWaveformWriter writer;
    auto sim = create_native_simulator(&writer);
    ASSERT_NE(sim, nullptr);

    sim->initialize(unit, "top");
    sim->run(ir_test_config(10));

    // continue should return false (engine should continue running)
    bool paused = sim->handle_cli_command("continue");
    EXPECT_FALSE(paused) << "continue should return false (resume simulation)";

    // run alias
    paused = sim->handle_cli_command("run");
    EXPECT_FALSE(paused);
}

// ========================================================================
// TEST 8: CLI pause command - pause simulation
// ========================================================================
TEST(InteractiveCLITest, PauseCommand) {
    ir::ProceduralBlock init = make_initial_block("init_block", make_stmt_vec(
        make_assign("top.sig", make_const(1, 1))
    ));

    ir::IRModule mod = make_module("top",
        { {"sig", ir::DataType::Logic, 1, "", false} },
        {},
        make_pb_vec(std::move(init))
    );

    ir::CompileUnit unit = make_compile_unit("top", std::move(mod));

    TestWaveformWriter writer;
    auto sim = create_native_simulator(&writer);
    ASSERT_NE(sim, nullptr);

    sim->initialize(unit, "top");
    sim->run(ir_test_config(10));

    bool paused = sim->handle_cli_command("pause");
    EXPECT_TRUE(paused) << "pause should return true (engine stays paused)";
}

// ========================================================================
// TEST 9: CLI help command
// ========================================================================
TEST(InteractiveCLITest, HelpCommand) {
    ir::ProceduralBlock init = make_initial_block("init_block", make_stmt_vec(
        make_assign("top.sig", make_const(1, 1))
    ));

    ir::IRModule mod = make_module("top",
        { {"sig", ir::DataType::Logic, 1, "", false} },
        {},
        make_pb_vec(std::move(init))
    );

    ir::CompileUnit unit = make_compile_unit("top", std::move(mod));

    TestWaveformWriter writer;
    auto sim = create_native_simulator(&writer);
    ASSERT_NE(sim, nullptr);

    sim->initialize(unit, "top");
    sim->run(ir_test_config(10));

    std::ostringstream captured_out;
    auto old_buf = std::cout.rdbuf(captured_out.rdbuf());
    bool paused = sim->handle_cli_command("help");
    std::cout.rdbuf(old_buf);

    EXPECT_TRUE(paused);
    EXPECT_NE(captured_out.str().find("Available CLI commands"), std::string::npos);
    EXPECT_NE(captured_out.str().find("print"), std::string::npos);
    EXPECT_NE(captured_out.str().find("force"), std::string::npos);
    EXPECT_NE(captured_out.str().find("step"), std::string::npos);
    EXPECT_NE(captured_out.str().find("continue"), std::string::npos);
    EXPECT_NE(captured_out.str().find("pause"), std::string::npos);
    EXPECT_NE(captured_out.str().find("help"), std::string::npos);
}

// ========================================================================
// TEST 10: CLI unknown command
// ========================================================================
TEST(InteractiveCLITest, UnknownCommand) {
    ir::ProceduralBlock init = make_initial_block("init_block", make_stmt_vec(
        make_assign("top.sig", make_const(1, 1))
    ));

    ir::IRModule mod = make_module("top",
        { {"sig", ir::DataType::Logic, 1, "", false} },
        {},
        make_pb_vec(std::move(init))
    );

    ir::CompileUnit unit = make_compile_unit("top", std::move(mod));

    TestWaveformWriter writer;
    auto sim = create_native_simulator(&writer);
    ASSERT_NE(sim, nullptr);

    sim->initialize(unit, "top");
    sim->run(ir_test_config(10));

    std::ostringstream captured_out;
    auto old_buf = std::cout.rdbuf(captured_out.rdbuf());
    bool paused = sim->handle_cli_command("unknown_cmd");
    std::cout.rdbuf(old_buf);

    EXPECT_TRUE(paused);
    EXPECT_NE(captured_out.str().find("Unknown command"), std::string::npos);
}

// ========================================================================
// TEST 11: CLI force with multi-bit signal
// ========================================================================
TEST(InteractiveCLITest, ForceMultiBitSignal) {
    ir::ProceduralBlock init = make_initial_block("init_block", make_stmt_vec(
        make_assign("top.bus", make_const(0, 8))
    ));

    ir::IRModule mod = make_module("top",
        { {"bus", ir::DataType::Logic, 8, "", false} },
        {},
        make_pb_vec(std::move(init))
    );

    ir::CompileUnit unit = make_compile_unit("top", std::move(mod));

    TestWaveformWriter writer;
    auto sim = create_native_simulator(&writer);
    ASSERT_NE(sim, nullptr);

    sim->initialize(unit, "top");
    sim->run(ir_test_config(10));

    std::ostringstream captured_out;
    auto old_buf = std::cout.rdbuf(captured_out.rdbuf());
    bool paused = sim->handle_cli_command("force top.bus 255");
    std::cout.rdbuf(old_buf);

    EXPECT_TRUE(paused);
    EXPECT_NE(captured_out.str().find("Forced top.bus = 255"), std::string::npos);

    // Verify value
    std::ostringstream captured_out2;
    auto old_buf2 = std::cout.rdbuf(captured_out2.rdbuf());
    sim->handle_cli_command("print top.bus");
    std::cout.rdbuf(old_buf2);

    EXPECT_NE(captured_out2.str().find("255"), std::string::npos);
}

// ========================================================================
// TEST 12: CLI force with invalid value (should default to 0)
// ========================================================================
TEST(InteractiveCLITest, ForceInvalidValue) {
    ir::ProceduralBlock init = make_initial_block("init_block", make_stmt_vec(
        make_assign("top.sig", make_const(1, 1))
    ));

    ir::IRModule mod = make_module("top",
        { {"sig", ir::DataType::Logic, 1, "", false} },
        {},
        make_pb_vec(std::move(init))
    );

    ir::CompileUnit unit = make_compile_unit("top", std::move(mod));

    TestWaveformWriter writer;
    auto sim = create_native_simulator(&writer);
    ASSERT_NE(sim, nullptr);

    sim->initialize(unit, "top");
    sim->run(ir_test_config(10));

    std::ostringstream captured_out;
    auto old_buf = std::cout.rdbuf(captured_out.rdbuf());
    bool paused = sim->handle_cli_command("force top.sig invalid");
    std::cout.rdbuf(old_buf);

    EXPECT_TRUE(paused);
    EXPECT_NE(captured_out.str().find("Forced top.sig = 0"), std::string::npos);
}

} // namespace runtime
} // namespace devsil