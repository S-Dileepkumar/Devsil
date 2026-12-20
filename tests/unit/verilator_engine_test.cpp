// SIM-RUNTIME-01 — GTest for VerilatorEngine (T-005)
// Verifies the VerilatorEngine drives the binary and returns a real SimResult.

#include "../src/runtime/engine.h"
#include "../src/runtime/vcd_parser.h"
#include "../src/runtime/waveform.h"
#include <gtest/gtest.h>
#include <filesystem>
#include <fstream>
#include <memory>

// Minimal IWaveformWriter that records events for assertions.
class TestWaveformWriter : public devsil::runtime::IWaveformWriter {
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
    void write_event(const devsil::runtime::WaveformEvent& event) override {
        events_.push_back({event.timestamp_ns, event.signal_hierarchical_name, event.value});
    }
    void write_events(const std::vector<devsil::runtime::WaveformEvent>& events) override {
        for (const auto& e : events) write_event(e);
    }
    bool close() override { return true; }

    std::string file_;
    std::vector<RecordedEvent> events_;
};

// Helper: build a SimConfig for the adder specimen (combinational, no clock).
static devsil::runtime::SimConfig adder_config() {
    return {
        .sim_duration_ns = 10,          // tiny so tests are fast
        .source_file = "tests/specimens/adder.sv",
        .top_module = "adder",
        .clock_port = "",               // adder has no clock port
    };
}

TEST(VerilatorEngineTest, AdderPassesAndEmitsEvents) {
    TestWaveformWriter writer;
    auto sim = devsil::runtime::create_verilator_simulator(&writer);
    ASSERT_NE(sim, nullptr);

    devsil::runtime::SimResult result = sim->run(adder_config());

    // End-to-end proof: the run passed and VCD events were forwarded.
    EXPECT_EQ(result.status, devsil::runtime::SimResult::Status::Pass);
    EXPECT_EQ(result.final_time_ns, 10u);
    EXPECT_FALSE(result.vcd_path.empty());
    ASSERT_FALSE(writer.events_.empty());
}

TEST(VerilatorEngineTest, ConfigurableDuration) {
    auto sim = devsil::runtime::create_verilator_simulator();
    ASSERT_NE(sim, nullptr);

    auto cfg = devsil::runtime::SimConfig{
        .sim_duration_ns = 5,
        .source_file = "tests/specimens/adder.sv",
        .top_module = "adder",
        .clock_port = "",
    };

    devsil::runtime::SimResult result = sim->run(cfg);

    EXPECT_NE(result.final_time_ns, 0u);
    EXPECT_FALSE(result.vcd_path.empty());
}

// --- T-007 Phase 0: vcd_parser.h exercised on a synthetic VCD ---

namespace {

// Write a synthetic VCD and return its path. Exercises the two hardening
// cases the old single-char parser got wrong: a multi-char value id and a
// non-1ps $timescale.
std::string write_synthetic_vcd() {
    const std::string path =
        std::filesystem::temp_directory_path() / "devsil_vcd_parser_test.vcd";
    std::ofstream f(path);
    f << "$timescale 1ns $end\n"
      << "$var wire 8 \" a [7:0] $end\n"      // multi-char id \"
      << "$var wire 1 $ b\n"                  // single-char id $
      << "$enddefinitions $end\n"
      << "#0\n"
      << "b00000001\"\n"
      << "0$\n"
      << "#4\n"
      << "b00000011\"\n"
      << "1$\n";
    return path;
}

}  // namespace

TEST(VcdParserTest, MultiCharIdAndTimescale) {
    TestWaveformWriter writer;
    const std::string path = write_synthetic_vcd();
    devsil::runtime::emit_vcd_events(path, &writer, 100);

    // One event per value line: a[7:0] x2, b x2.
    ASSERT_EQ(writer.events_.size(), 4u);
    // 1ns timescale: #4 -> 4ns. Name keeps the $var bit range, as Verilator
    // emits it ("a [7:0]").
    EXPECT_EQ(writer.events_[0].timestamp_ns, 0u);
    EXPECT_EQ(writer.events_[0].signal_hierarchical_name, "a [7:0]");
    EXPECT_EQ(writer.events_[0].value, "b00000001");
    EXPECT_EQ(writer.events_[1].timestamp_ns, 0u);
    EXPECT_EQ(writer.events_[1].signal_hierarchical_name, "b");
    EXPECT_EQ(writer.events_[2].timestamp_ns, 4u);
    EXPECT_EQ(writer.events_[2].signal_hierarchical_name, "a [7:0]");
    EXPECT_EQ(writer.events_[2].value, "b00000011");
    EXPECT_EQ(writer.events_[3].timestamp_ns, 4u);
    EXPECT_EQ(writer.events_[3].signal_hierarchical_name, "b");

    std::error_code ec;
    std::filesystem::remove(path, ec);
}

TEST(VcdParserTest, TimescaleUnits) {
    using devsil::runtime::timescale_to_ps;
    EXPECT_EQ(timescale_to_ps("ps", 1), 1u);
    EXPECT_EQ(timescale_to_ps("ns", 1), 1000u);
    EXPECT_EQ(timescale_to_ps("us", 1), 1000000u);
    EXPECT_EQ(timescale_to_ps("fs", 1), 0u);  // sub-ps -> floor sentinel
    EXPECT_EQ(timescale_to_ps("", 5), 5u);     // unitless = ps
}
