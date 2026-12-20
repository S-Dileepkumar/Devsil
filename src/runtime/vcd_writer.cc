// WAVEGEN-01 — VCD waveform writer implementation
// Writes IEEE 1364 compliant VCD output.

#include "waveform.h"
#include <fstream>
#include <sstream>
#include <memory>

namespace devsil {
namespace runtime {

class VcdWriter : public IWaveformWriter {
public:
    bool open(const std::string& filepath) override {
        file_.open(filepath);
        return file_.is_open();
    }

    void write_header(const std::vector<std::string>& signal_declarations) override {
        file_ << "$date\n";
        file_ << "   " << __DATE__ << " " << __TIME__ << "\n";
        file_ << "$end\n";
        file_ << "$version\n";
        file_ << "DevSil VCD Writer (MVP)\n";
        file_ << "$end\n";
        file_ << "$timescale 1ns\n";
        file_ << "$end\n";

        // One scope containing all $var declarations (IEEE 1364 VCD format)
        file_ << "$scope module top $end\n";
        for (const auto& decl : signal_declarations) {
            file_ << "$var wire 1 " << decl << ' ' << decl << " $end\n";
        }
        file_ << "$upscope $end\n";
        file_ << "$enddefinitions $end\n";
        file_ << "$dumpvars\n";
    }

    void write_event(const WaveformEvent& event) override {
        write_events({event});
    }

    void write_events(const std::vector<WaveformEvent>& events) override {
        // IEEE 1364 VCD: `#<time>` line precedes value-change lines.
        // shortcut: one # line per event (no dedup of same-timestamp batches),
        // dedup when the engine emits timestamp-ordered batches at scale.
        for (const auto& ev : events) {
            file_ << '#' << ev.timestamp_ns << '\n';
            if (ev.value.size() == 1 &&
                (ev.value[0] == '0' || ev.value[0] == '1' ||
                 ev.value[0] == 'x' || ev.value[0] == 'z' ||
                 ev.value[0] == 'X' || ev.value[0] == 'Z')) {
                file_ << ev.value << ev.signal_hierarchical_name << '\n';
            } else if (!ev.value.empty() && (ev.value[0] == 'b' || ev.value[0] == 'B')) {
                file_ << ev.value << ' ' << ev.signal_hierarchical_name << '\n';
            } else {
                file_ << 'b' << ev.value << ' ' << ev.signal_hierarchical_name << '\n';
            }
        }
    }

    bool close() override {
        file_ << "$dumpoff\n";
        file_.close();
        return true;
    }

private:
    std::ofstream file_;
};

std::unique_ptr<IWaveformWriter> create_vcd_writer() {
    return std::make_unique<VcdWriter>();
}

}  // namespace runtime
}  // namespace devsil
