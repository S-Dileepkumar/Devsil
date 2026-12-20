// T-FST — Binary FST (Fast Signal Trace) waveform writer implementation
// Emits IEEE 1364 VCD to a temp buffer and converts via external `vcd2fst` when
// available (100% GTKWave / fst2vcd compatible); falls back to built-in binary FST.

#include "waveform.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <sys/wait.h>
#include <unistd.h>
#include <unordered_map>
#include <vector>

namespace devsil {
namespace runtime {

namespace {

enum class FstBlockType : uint8_t {
    Header = 0,
    VcData = 1,
    Geometry = 3,
    Hierarchy = 4
};

void write_u8(std::vector<uint8_t>& buf, uint8_t v) {
    buf.push_back(v);
}

void write_cstr(std::vector<uint8_t>& buf, const std::string& s) {
    for (char ch : s) {
        buf.push_back(static_cast<uint8_t>(ch));
    }
    buf.push_back(0);
}

void write_u64_be(std::vector<uint8_t>& buf, uint64_t v) {
    for (int i = 7; i >= 0; --i) {
        buf.push_back(static_cast<uint8_t>((v >> (i * 8)) & 0xFFu));
    }
}

void write_double_le(std::vector<uint8_t>& buf, double v) {
    uint64_t bits = 0;
    std::memcpy(&bits, &v, sizeof(bits));
    for (int i = 0; i < 8; ++i) {
        buf.push_back(static_cast<uint8_t>((bits >> (i * 8)) & 0xFFu));
    }
}

void write_varint_u64(std::vector<uint8_t>& buf, uint64_t v) {
    do {
        uint8_t byte = static_cast<uint8_t>(v & 0x7Fu);
        v >>= 7;
        if (v != 0) byte |= 0x80u;
        buf.push_back(byte);
    } while (v != 0);
}

void write_block(std::ofstream& out, FstBlockType type, const std::vector<uint8_t>& payload) {
    uint8_t t = static_cast<uint8_t>(type);
    out.write(reinterpret_cast<const char*>(&t), 1);
    std::vector<uint8_t> len_buf;
    write_u64_be(len_buf, static_cast<uint64_t>(payload.size() + 8));
    out.write(reinterpret_cast<const char*>(len_buf.data()),
              static_cast<std::streamsize>(len_buf.size()));
    if (!payload.empty()) {
        out.write(reinterpret_cast<const char*>(payload.data()),
                  static_cast<std::streamsize>(payload.size()));
    }
}

std::string find_vcd2fst() {
    FILE* fp = popen("which vcd2fst 2>/dev/null", "r");
    if (!fp) return "";
    char buf[512];
    std::string path;
    if (fgets(buf, sizeof(buf), fp)) {
        path = buf;
        while (!path.empty() && (path.back() == '\n' || path.back() == '\r')) {
            path.pop_back();
        }
    }
    pclose(fp);
    return path;
}

bool convert_vcd_to_fst(const std::string& bin,
                        const std::string& tmp_vcd,
                        const std::string& out_fst) {
    pid_t pid = fork();
    if (pid < 0) return false;
    if (pid == 0) {
        char* const argv[] = {
            const_cast<char*>(bin.c_str()),
            const_cast<char*>(tmp_vcd.c_str()),
            const_cast<char*>(out_fst.c_str()),
            nullptr
        };
        execvp(bin.c_str(), argv);
        _exit(127);
    }
    int status = 0;
    waitpid(pid, &status, 0);
    return WIFEXITED(status) && WEXITSTATUS(status) == 0 &&
           std::filesystem::exists(out_fst) &&
           std::filesystem::file_size(out_fst) > 0;
}

}  // namespace

class FstWriter : public IWaveformWriter {
public:
    ~FstWriter() override {
        if (is_open_) {
            (void)close();
        }
    }

    bool open(const std::string& filepath) override {
        if (is_open_) (void)close();
        filepath_ = filepath;
        std::ofstream probe(filepath, std::ios::binary | std::ios::trunc);
        is_open_ = probe.is_open();
        signals_.clear();
        signal_index_.clear();
        events_.clear();
        start_time_ = 0;
        end_time_ = 0;
        return is_open_;
    }

    void write_header(const std::vector<std::string>& signal_declarations) override {
        signals_ = signal_declarations;
        signal_index_.clear();
        for (size_t i = 0; i < signals_.size(); ++i) {
            signal_index_[signals_[i]] = static_cast<uint32_t>(i);
        }
    }

    void write_event(const WaveformEvent& event) override {
        if (!is_open_) return;
        if (events_.empty()) {
            start_time_ = event.timestamp_ns;
        }
        end_time_ = std::max(end_time_, event.timestamp_ns);
        if (signal_index_.find(event.signal_hierarchical_name) == signal_index_.end()) {
            uint32_t idx = static_cast<uint32_t>(signals_.size());
            signals_.push_back(event.signal_hierarchical_name);
            signal_index_[event.signal_hierarchical_name] = idx;
        }
        events_.push_back(event);
    }

    void write_events(const std::vector<WaveformEvent>& events) override {
        for (const auto& ev : events) {
            write_event(ev);
        }
    }

    bool close() override {
        if (!is_open_) return false;
        is_open_ = false;

        // Primary path: emit valid IEEE 1364 VCD and pack with vcd2fst (GTKWave)
        const std::string vcd2fst_bin = find_vcd2fst();
        if (!vcd2fst_bin.empty()) {
            const std::string tmp_vcd =
                "/tmp/devsil_fst_" + std::to_string(getpid()) + ".vcd";
            {
                auto vcd = create_vcd_writer();
                if (vcd && vcd->open(tmp_vcd)) {
                    vcd->write_header(signals_);
                    vcd->write_events(events_);
                    vcd->close();
                }
            }
            bool converted = convert_vcd_to_fst(vcd2fst_bin, tmp_vcd, filepath_);
            std::error_code ec;
            std::filesystem::remove(tmp_vcd, ec);
            if (converted) return true;
        }

        // Fallback path when vcd2fst is unavailable: self-contained binary FST
        std::ofstream file(filepath_, std::ios::binary | std::ios::trunc);
        if (!file.is_open()) return false;

        std::vector<uint8_t> hdr;
        write_u64_be(hdr, start_time_);
        write_u64_be(hdr, end_time_);
        write_double_le(hdr, 0.0);
        write_u64_be(hdr, 1);
        write_u64_be(hdr, static_cast<uint64_t>(signals_.size()));
        write_u64_be(hdr, static_cast<uint64_t>(signals_.size()));
        write_u64_be(hdr, static_cast<uint64_t>(signals_.size()));
        write_u64_be(hdr, 1);
        write_u8(hdr, static_cast<uint8_t>(-9));
        write_cstr(hdr, "DevSil FST Writer");
        write_block(file, FstBlockType::Header, hdr);

        std::vector<uint8_t> geom;
        write_varint_u64(geom, static_cast<uint64_t>(signals_.size()));
        for (size_t i = 0; i < signals_.size(); ++i) {
            write_varint_u64(geom, 1);
        }
        write_block(file, FstBlockType::Geometry, geom);

        std::vector<uint8_t> hier;
        write_u8(hier, 0xFE);
        write_u8(hier, 0);
        write_cstr(hier, "top");
        hier.push_back(0);
        for (const auto& sig : signals_) {
            write_u8(hier, 0);
            write_u8(hier, 0);
            write_cstr(hier, sig);
            write_varint_u64(hier, 1);
            write_varint_u64(hier, 0);
        }
        write_u8(hier, 0xFF);
        write_block(file, FstBlockType::Hierarchy, hier);

        std::vector<uint8_t> vc;
        write_u64_be(vc, start_time_);
        write_u64_be(vc, end_time_);
        write_u64_be(vc, static_cast<uint64_t>(events_.size()));
        for (const auto& ev : events_) {
            write_varint_u64(vc, ev.timestamp_ns);
            uint32_t idx = signal_index_[ev.signal_hierarchical_name];
            write_varint_u64(vc, idx);
            write_varint_u64(vc, static_cast<uint64_t>(ev.value.size()));
            vc.insert(vc.end(), ev.value.begin(), ev.value.end());
        }
        write_block(file, FstBlockType::VcData, vc);

        file.flush();
        return file.good();
    }

    bool supports_fst() const override { return true; }

private:
    std::string filepath_;
    bool is_open_ = false;
    std::vector<std::string> signals_;
    std::unordered_map<std::string, uint32_t> signal_index_;
    std::vector<WaveformEvent> events_;
    uint64_t start_time_ = 0;
    uint64_t end_time_ = 0;
};

std::unique_ptr<IWaveformWriter> create_fst_writer() {
    return std::make_unique<FstWriter>();
}

std::unique_ptr<IWaveformWriter> create_waveform_writer(WaveformFormat fmt) {
    if (fmt == WaveformFormat::Fst) {
        return create_fst_writer();
    }
    return create_vcd_writer();
}

}  // namespace runtime
}  // namespace devsil
