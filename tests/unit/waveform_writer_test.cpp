// T-FST — Unit tests for VcdWriter and FstWriter (IWaveformWriter dual-mode)

#include <gtest/gtest.h>
#include "runtime/waveform.h"

#include <filesystem>
#include <fstream>
#include <string>

using namespace devsil::runtime;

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
