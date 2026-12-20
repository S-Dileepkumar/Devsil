#pragma once
// WAVEGEN-01 — VCD waveform writer interface (component_architecture.md §9)
// Called by: src/runtime/simulator.cpp, tests/unit/waveform_test.cpp

#include <string>
#include <vector>
#include <cstdint>
#include <memory>

namespace devsil {
namespace runtime {

struct WaveformEvent {
    uint64_t timestamp_ns = 0;
    std::string signal_hierarchical_name;
    std::string value;
};

enum class WaveformFormat { Vcd, Fst };

class IWaveformWriter {
public:
    virtual ~IWaveformWriter() = default;
    virtual bool open(const std::string& filepath)                            = 0;
    virtual void write_header(const std::vector<std::string>& signal_declarations) = 0;
    virtual void write_event(const WaveformEvent& event)                       = 0;
    virtual void write_events(const std::vector<WaveformEvent>& events)        = 0;
    virtual bool close()                                                       = 0;
    // T-FST: additive capability query (default false for VCD/test mocks)
    virtual bool supports_fst() const { return false; }
};

// Factory functions
std::unique_ptr<IWaveformWriter> create_vcd_writer();
std::unique_ptr<IWaveformWriter> create_fst_writer();
std::unique_ptr<IWaveformWriter> create_waveform_writer(WaveformFormat fmt);

}  // namespace runtime
}  // namespace devsil
