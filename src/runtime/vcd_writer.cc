// WAVEGEN-01 — VCD waveform writer implementation
// Writes IEEE 1364 compliant VCD output.

#include "waveform.h"
#include <algorithm>
#include <fstream>
#include <memory>
#include <sstream>
#include <unordered_map>
#include <vector>

namespace devsil {
namespace runtime {

namespace {
// IEEE 1364 §18.2.1: VCD identifier codes use printable ASCII '!' (33) .. '~' (126).
std::string make_vcd_id(size_t index) {
    constexpr char kMin = '!';
    constexpr size_t kBase = '~' - '!' + 1;  // 94
    std::string id;
    do {
        id.push_back(static_cast<char>(kMin + (index % kBase)));
        index /= kBase;
    } while (index > 0);
    return id;
}

size_t infer_width(const std::string& val) {
    if (val.size() > 1 && (val[0] == 'b' || val[0] == 'B')) {
        return val.size() - 1;
    }
    if (val.size() > 1 && val[0] != '0' && val[0] != '1' &&
        val[0] != 'x' && val[0] != 'z' && val[0] != 'X' && val[0] != 'Z') {
        return val.size();
    }
    return 1;
}
}  // namespace

class VcdWriter : public IWaveformWriter {
public:
    bool open(const std::string& filepath) override {
        file_.open(filepath);
        header_written_ = false;
        has_timestamp_ = false;
        last_timestamp_ns_ = 0;
        total_events_ = 0;
        xz_events_ = 0;
        signals_.clear();
        id_map_.clear();
        width_map_.clear();
        pending_events_.clear();
        return file_.is_open();
    }

    void write_header(const std::vector<std::string>& signal_declarations) override {
        signals_ = signal_declarations;
        id_map_.clear();
        width_map_.clear();
        for (const auto& decl : signals_) {
            ensure_signal(decl, 1);
        }
        header_written_ = false;
    }

    void write_event(const WaveformEvent& event) override {
        write_events({event});
    }

    void write_events(const std::vector<WaveformEvent>& events) override {
        if (!file_.is_open()) return;
        for (const auto& ev : events) {
            const size_t w = infer_width(ev.value);
            ensure_signal(ev.signal_hierarchical_name, w);
            if (!header_written_) {
                if (ev.timestamp_ns == 0) {
                    pending_events_.push_back(ev);
                    continue;
                }
                flush_header();
            }
            emit_event(ev);
        }
    }

    bool close() override {
        if (!file_.is_open()) return false;
        if (!header_written_) {
            flush_header();
        }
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
    void ensure_signal(const std::string& name, size_t width) {
        if (id_map_.find(name) == id_map_.end()) {
            const std::string id = make_vcd_id(id_map_.size());
            id_map_[name] = id;
            if (std::find(signals_.begin(), signals_.end(), name) == signals_.end()) {
                signals_.push_back(name);
            }
        }
        auto& stored = width_map_[name];
        if (width > stored) stored = width;
    }

    void flush_header() {
        header_written_ = true;
        file_ << "$date\n";
        file_ << "   " << __DATE__ << " " << __TIME__ << "\n";
        file_ << "$end\n";
        file_ << "$version\n";
        file_ << "DevSil VCD Writer (v0.2.0 — IEEE 1364, timestamp-deduped, 4-state)\n";
        file_ << "$end\n";
        file_ << "$comment\n";
        file_ << "   signals=" << signals_.size() << " format=vcd\n";
        file_ << "$end\n";
        file_ << "$timescale 1ns\n";
        file_ << "$end\n";

        file_ << "$scope module top $end\n";
        for (const auto& decl : signals_) {
            const size_t w = width_map_.count(decl) ? width_map_[decl] : 1;
            const std::string& id = id_map_.at(decl);
            if (w > 1) {
                file_ << "$var wire " << w << ' ' << id << ' ' << decl
                      << " [" << (w - 1) << ":0] $end\n";
            } else {
                file_ << "$var wire 1 " << id << ' ' << decl << " $end\n";
            }
        }
        file_ << "$upscope $end\n";
        file_ << "$enddefinitions $end\n";
        file_ << "$dumpvars\n";
        file_ << "$end\n";

        for (const auto& ev : pending_events_) {
            emit_event(ev);
        }
        pending_events_.clear();
    }

    void emit_event(const WaveformEvent& ev) {
        if (!has_timestamp_ || ev.timestamp_ns != last_timestamp_ns_) {
            file_ << '#' << ev.timestamp_ns << '\n';
            last_timestamp_ns_ = ev.timestamp_ns;
            has_timestamp_ = true;
        }
        ++total_events_;
        if (ev.value.find_first_of("xXzZ") != std::string::npos) {
            ++xz_events_;
        }
        const std::string& id = id_map_.at(ev.signal_hierarchical_name);
        const size_t w = width_map_.count(ev.signal_hierarchical_name)
            ? width_map_[ev.signal_hierarchical_name]
            : 1;
        if (w == 1 && ev.value.size() == 1 &&
            (ev.value[0] == '0' || ev.value[0] == '1' ||
             ev.value[0] == 'x' || ev.value[0] == 'z' ||
             ev.value[0] == 'X' || ev.value[0] == 'Z')) {
            file_ << ev.value << id << '\n';
        } else if (!ev.value.empty() && (ev.value[0] == 'b' || ev.value[0] == 'B')) {
            file_ << ev.value << ' ' << id << '\n';
        } else {
            file_ << 'b' << ev.value << ' ' << id << '\n';
        }
    }

    std::ofstream file_;
    bool header_written_ = false;
    bool has_timestamp_ = false;
    uint64_t last_timestamp_ns_ = 0;
    uint64_t total_events_ = 0;
    uint64_t xz_events_ = 0;
    std::vector<std::string> signals_;
    std::unordered_map<std::string, std::string> id_map_;
    std::unordered_map<std::string, size_t> width_map_;
    std::vector<WaveformEvent> pending_events_;
};

std::unique_ptr<IWaveformWriter> create_vcd_writer() {
    return std::make_unique<VcdWriter>();
}

}  // namespace runtime
}  // namespace devsil
