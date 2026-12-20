// T-FST — Binary FST (Fast Signal Trace) waveform writer implementation
// Self-contained Apache-2.0 binary FST writer (header, geometry, hierarchy, vcdata).

#include "waveform.h"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <memory>
#include <string>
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
    // Block length includes the 8-byte length field itself in FST
    write_u64_be(len_buf, static_cast<uint64_t>(payload.size() + 8));
    out.write(reinterpret_cast<const char*>(len_buf.data()),
              static_cast<std::streamsize>(len_buf.size()));
    if (!payload.empty()) {
        out.write(reinterpret_cast<const char*>(payload.data()),
                  static_cast<std::streamsize>(payload.size()));
    }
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
        file_.open(filepath, std::ios::binary | std::ios::trunc);
        is_open_ = file_.is_open();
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

        // 1. Header block
        std::vector<uint8_t> hdr;
        write_u64_be(hdr, start_time_);
        write_u64_be(hdr, end_time_);
        write_double_le(hdr, 0.0);  // real endianness check
        write_u64_be(hdr, 1);       // writer memory use
        write_u64_be(hdr, static_cast<uint64_t>(signals_.size()));  // num scopes/vars
        write_u64_be(hdr, static_cast<uint64_t>(signals_.size()));  // num vars
        write_u64_be(hdr, static_cast<uint64_t>(signals_.size()));  // num handles
        write_u64_be(hdr, 1);       // num vcdata blocks
        write_u8(hdr, static_cast<uint8_t>(-9));  // timescale: 1ns (10^-9)
        const std::string writer_id = "DevSil FST Writer";
        write_cstr(hdr, writer_id);
        write_block(file_, FstBlockType::Header, hdr);

        // 2. Geometry block (1-bit default per signal)
        std::vector<uint8_t> geom;
        write_varint_u64(geom, static_cast<uint64_t>(signals_.size()));
        for (size_t i = 0; i < signals_.size(); ++i) {
            write_varint_u64(geom, 1);
        }
        write_block(file_, FstBlockType::Geometry, geom);

        // 3. Hierarchy block (top scope + signal names)
        std::vector<uint8_t> hier;
        write_u8(hier, 0xFE);  // FST_HT_SCOPE
        write_u8(hier, 0);     // FST_ST_VCD_MODULE
        const std::string top = "top";
        write_cstr(hier, top);
        hier.push_back(0);     // component name
        for (const auto& sig : signals_) {
            write_u8(hier, 0);  // FST_VT_VCD_WIRE
            write_u8(hier, 0);  // FST_VD_IMPLICIT
            write_cstr(hier, sig);
            write_varint_u64(hier, 1);  // 1-bit width
            write_varint_u64(hier, 0);  // new handle
        }
        write_u8(hier, 0xFF);  // FST_HT_UPSCOPE
        write_block(file_, FstBlockType::Hierarchy, hier);

        // 4. Value-change data block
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
        write_block(file_, FstBlockType::VcData, vc);

        file_.flush();
        bool ok = file_.good();
        file_.close();
        is_open_ = false;
        return ok;
    }

    bool supports_fst() const override { return true; }

private:
    std::string filepath_;
    std::ofstream file_;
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
