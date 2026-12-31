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
        has_timestamp_ = false;
        last_timestamp_ns_ = 0;
        total_events_ = 0;
        xz_events_ = 0;
        return file_.is_open();
    }

    void write_header(const std::vector<std::string>& signal_declarations) override {
        file_ << "$date\n";
        file_ << "   " << __DATE__ << " " << __TIME__ << "\n";
        file_ << "$end\n";
        file_ << "$version\n";
        file_ << "DevSil VCD Writer (v0.2.0 — IEEE 1364, timestamp-deduped, 4-state)\n";
        file_ << "$end\n";
        file_ << "$comment\n";
        file_ << "   signals=" << signal_declarations.size() << " format=vcd\n";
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
        file_ << "$end\n";
    }

    void write_event(const WaveformEvent& event) override {
        write_events({event});
    }

    void write_events(const std::vector<WaveformEvent>& events) override {
        if (!file_.is_open()) return;
        // IEEE 1364 VCD: deduplicate consecutive identical `#<time>` headers
        // for cleaner, smaller traces for both GTKWave and AI log parsers.
        for (const auto& ev : events) {
            if (!has_timestamp_ || ev.timestamp_ns != last_timestamp_ns_) {
                file_ << '#' << ev.timestamp_ns << '\n';
                last_timestamp_ns_ = ev.timestamp_ns;
                has_timestamp_ = true;
            }
            ++total_events_;
            if (ev.value.find_first_of("xXzZ") != std::string::npos) {
                ++xz_events_;
            }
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
        if (!file_.is_open()) return false;
        file_ << "$dumpoff\n";
        file_ << "$end\n";
        file_ << "$comment\n";
        file_ << "   devsil_summary events=" << total_events_
              << " xz_events=" << xz_events_
              << " final_time_ns=" << last_timestamp_ns_ << "\n";
        file_ << "$end\n";
        file_.close();
        return true;
    }

private:
    std::ofstream file_;
    bool has_timestamp_ = false;
    uint64_t last_timestamp_ns_ = 0;
    uint64_t total_events_ = 0;
    uint64_t xz_events_ = 0;
};

std::unique_ptr<IWaveformWriter> create_vcd_writer() {
    return std::make_unique<VcdWriter>();
}

}  // namespace runtime
}  // namespace devsil
