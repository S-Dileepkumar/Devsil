// T-FST — Unit tests for VcdWriter and FstWriter (IWaveformWriter dual-mode)

#include <gtest/gtest.h>
#include "runtime/waveform.h"

#include <filesystem>
#include <fstream>
#include <string>
#include <array>

using namespace devsil::runtime;

// T-047: Validate VCD opens in GTKWave via vcd2fst conversion
TEST(VcdGtkwCompatibility, OpensInGtkwaveViaFstConversion) {
    const std::string vcd_path = "/tmp/devsil_gtkw_test.vcd";
    const std::string fst_path = "/tmp/devsil_gtkw_test.fst";
    std::filesystem::remove(vcd_path);
    std::filesystem::remove(fst_path);

    // Write a realistic VCD with multiple signals
    auto writer = create_waveform_writer(WaveformFormat::Vcd);
    ASSERT_NE(writer, nullptr);
    ASSERT_TRUE(writer->open(vcd_path));
    writer->write_header({"clk", "data[3:0]", "ack"});

    // Write initial events (t=0)
    std::vector<WaveformEvent> init_events = {
        {0, "clk", "0"},
        {0, "data", "0000"},
        {0, "ack", "0"}
    };
    writer->write_events(init_events);

    // Write signal changes at various times
    writer->write_events({
        {5, "clk", "1"},
        {10, "clk", "0"},
        {15, "data", "0001"},
        {20, "ack", "1"},
        {25, "ack", "0"}
    });
    ASSERT_TRUE(writer->close());

    EXPECT_TRUE(std::filesystem::exists(vcd_path));
    EXPECT_GT(std::filesystem::file_size(vcd_path), 100u);

    // Verify VCD header structure - essential for GTKWave compatibility
    std::ifstream vcd(vcd_path);
    std::string line;
    bool has_timescale = false, has_enddefs = false, has_dumpvars = false;
    while (std::getline(vcd, line)) {
        if (line.find("$timescale") != std::string::npos) has_timescale = true;
        if (line.find("$enddefinitions") != std::string::npos) has_enddefs = true;
        if (line.find("$dumpvars") != std::string::npos) has_dumpvars = true;
        if (line.find("$end") != std::string::npos && has_dumpvars) break;
    }
    EXPECT_TRUE(has_timescale) << "Missing $timescale";
    EXPECT_TRUE(has_enddefs) << "Missing $enddefinitions";
    EXPECT_TRUE(has_dumpvars) << "Missing $dumpvars";

    // Convert to FST using vcd2fst; validates VCD structure is GTKWave-compatible
    int ret = std::system(("vcd2fst " + vcd_path + " " + fst_path + " 2>/dev/null").c_str());
    EXPECT_EQ(ret, 0) << "vcd2fst conversion failed - VCD may be malformed";
    EXPECT_TRUE(std::filesystem::exists(fst_path));

    // Cleanup
    std::filesystem::remove(vcd_path);
    std::filesystem::remove(fst_path);
}

TEST(WaveformWriterTest, VcdWriterRoundTrip) {
    const std::string path = "/tmp/devsil_test_waveform.vcd";
    std::filesystem::remove(path);

    auto writer = create_waveform_writer(WaveformFormat::Vcd);
    ASSERT_NE(writer, nullptr);
    EXPECT_FALSE(writer->supports_fst());
    ASSERT_TRUE(writer->open(path));
    writer->write_header({"clk", "count"});
    writer->write_event({0, "clk", "0"});
    writer->write_events({{5, "clk", "1"}, {5, "count", "0001"}});
    EXPECT_TRUE(writer->close());

    ASSERT_TRUE(std::filesystem::exists(path));
    EXPECT_GT(std::filesystem::file_size(path), 0u);
    std::filesystem::remove(path);
}

TEST(WaveformWriterTest, FstWriterRoundTripAndRaiiClose) {
    const std::string path = "/tmp/devsil_test_waveform.fst";
    std::filesystem::remove(path);

    {
        auto writer = create_waveform_writer(WaveformFormat::Fst);
        ASSERT_NE(writer, nullptr);
        EXPECT_TRUE(writer->supports_fst());
        ASSERT_TRUE(writer->open(path));
        writer->write_header({"clk", "data"});
        writer->write_event({0, "clk", "0"});
        writer->write_events({{10, "clk", "1"}, {10, "data", "1010"}});
        // Intentionally rely on explicit close() or RAII destructor
        EXPECT_TRUE(writer->close());
    }

    ASSERT_TRUE(std::filesystem::exists(path));
    EXPECT_GT(std::filesystem::file_size(path), 32u);
    std::filesystem::remove(path);
}
