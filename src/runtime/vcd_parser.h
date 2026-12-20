#pragma once
// T-007 Phase 0 — VCD value-line parser, split out of verilator_engine.cc so
// tests can exercise it on synthetic files (multi-char ids, $timescale).
// No Verilator symbols involved: pure string handling over IEEE 1364 VCD.

#include "waveform.h"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <string>
#include <vector>

namespace devsil {
namespace runtime {

// Verilator value tokens: either `b`+binary-digits (vectors) or a single
// 0/1/x/X/z/Z (width-1). Used to disambiguate value lines when ids may be
// multi-char or start with digits (58+ signals).
inline bool valid_vcd_value(const std::string& v) {
    if (v.empty()) {
        return false;
    }
    if (v.size() >= 2 && (v[0] == 'b' || v[0] == 'B')) {
        for (size_t i = 1; i < v.size(); ++i) {
            char c = v[i];
            if (c != '0' && c != '1' && c != 'x' && c != 'X' &&
                c != 'z' && c != 'Z') {
                return false;
            }
        }
        return true;
    }
    if (v.size() == 1) {
        char c = v[0];
        return c == '0' || c == '1' || c == 'x' || c == 'X' || c == 'z' ||
               c == 'Z';
    }
    return false;
}

// Strip a value line down to (id, value): pick the longest known $var
// identifier that is a suffix of the line AND whose remainder is a valid
// value token. Ties go to the longer id. Returns false if no known id
// suffix matches.
inline bool match_vcd_id(
    const std::string& line,
    const std::map<std::string, std::vector<std::string>>& id_name,
    std::string& id,
    std::string& value
) {
    size_t best = 0;
    for (const auto& [k, _] : id_name) {
        if (k.size() > best && line.size() > k.size()) {
            // Extract potential value part (everything before the ID suffix)
            std::string potential_value = line.substr(0, line.size() - k.size());
            // Trim trailing whitespace from value (VCD may have space before ID)
            while (!potential_value.empty() &&
                   (potential_value.back() == ' ' || potential_value.back() == '\t')) {
                potential_value.pop_back();
            }
            if (valid_vcd_value(potential_value) &&
                line.compare(line.size() - k.size(), k.size(), k) == 0) {
                best = k.size();
                id = k;
            }
        }
    }
    if (best == 0) {
        return false;
    }
    value = line.substr(0, line.size() - best);
    // Trim trailing whitespace from value
    while (!value.empty() && (value.back() == ' ' || value.back() == '\t')) {
        value.pop_back();
    }
    return true;
}

// $timescale units -> picoseconds (IEEE 1800 §20: s, ms, us, ns, ps, fs).
inline uint64_t timescale_to_ps(const std::string& unit, uint64_t magnitude) {
    if (unit.empty()) {
        return magnitude;
    }
    switch (unit[0]) {
        case 's':
            return magnitude * 1000ull * 1000ull * 1000ull * 1000ull;
        case 'm':
            return magnitude * 1000ull * 1000ull * 1000ull;
        case 'u':
            return magnitude * 1000ull * 1000ull;
        case 'n':
            return magnitude * 1000ull;
        case 'p':
            return magnitude;
        case 'f':
            return 0; // fs is sub-ps; floor to 0 (event granularity limit)
        default:
            return magnitude;
    }
}

// Parse `#<t>` timestamps and value lines from a VCD, emitting one event per
// value change through the writer. Handles multi-char VCD ids and any
// $timescale unit (fs floors to 0 ps).
inline void emit_vcd_events(
    const std::string& vcd_path,
    IWaveformWriter* writer,
    uint64_t sim_duration_ns
) {
    if (writer == nullptr || vcd_path.empty() ||
        !std::filesystem::exists(vcd_path)) {
        return;
    }
    std::ifstream vf(vcd_path);
    if (!vf.is_open()) {
        return;
    }

    uint64_t timescale_ps = 1000; // $timescale 1ps default
    std::map<std::string, std::vector<std::string>> id_name;
    std::map<std::string, std::string> last_value;
    uint64_t ts_ns = 0;
    bool in_defs = false;
    // Scope stack for $scope/$upscope: Verilator emits a nested scope tree
    // ($root wrapper "TOP" then one scope per module/instance). Qualify $var
    // names with the module chain so e.g. top port "in" and instance port
    // "u_right.in" don't collapse into one bare name.
    // shortcut: the Verilator "$root" wrapper scope is literally named TOP and
    // is dropped, matching native-engine names (<top>.<inst>.<sig>); drop the
    // qualification when reading a VCD from a non-Verilator source.
    std::vector<std::string> scopes;

    std::string line;
    while (std::getline(vf, line)) {
        // VCD tokens may be indented; dispatch on the first non-space char.
        auto first = line.find_first_not_of(" \t");
        if (first == std::string::npos) {
            continue;
        }
        line = line.substr(first);
        if (line[0] == '#') {
            uint64_t ticks = 0;
            try {
                ticks = std::stoull(line.substr(1));
            } catch (...) {
                continue;
            }
            // Convert ticks to ns using the $timescale (ps; 0 = fs).
            ts_ns = (timescale_ps == 0) ? ticks / 1000000
                                        : ticks * timescale_ps / 1000;
            if (ts_ns > sim_duration_ns) {
                break;
            }
            continue;
        }
        if (line[0] == '$') {
            if (line.rfind("$timescale", 0) == 0) {
                // "$timescale 1ns $end" — magnitude + unit.
                auto end = line.find("$end");
                std::string spec =
                    line.substr(11, (end == std::string::npos) ?
                                         std::string::npos :
                                         end - 11);
                size_t i = 0;
                while (i < spec.size() &&
                       (spec[i] == ' ' || (spec[i] >= '0' && spec[i] <= '9'))) {
                    ++i;
                }
                auto spec_end = spec.find_first_not_of("0123456789", i);
                if (spec_end == std::string::npos) {
                    spec_end = spec.size();
                }
                try {
                    uint64_t mag =
                        (i < spec_end) ? std::stoull(spec.substr(i, spec_end - i))
                                       : 1;
                    timescale_ps =
                        timescale_to_ps(spec.substr(spec_end), mag);
                } catch (...) {
                    timescale_ps = 1000;
                }
            }
            if (line.rfind("$scope ", 0) == 0) {
                // "$scope module u_right $end" — type, name, $end.
                auto end = line.find("$end");
                std::string spec = line.substr(7, (end == std::string::npos) ?
                                                        std::string::npos :
                                                        end - 7);
                auto sp = spec.find(' ');
                std::string type = spec.substr(0, sp);
                std::string name = spec.substr(sp + 1);
                while (!name.empty() && name.back() == ' ') {
                    name.pop_back();
                }
                // Drop the Verilator $root wrapper scope (named "TOP"):
                // native-engine signal names are <top>.<inst>.<sig>.
                if (type == "module" || type == "struct" || type == "union") {
                    if (!(scopes.empty() && name == "TOP")) {
                        scopes.push_back(name);
                    }
                }
            }
            if (line.rfind("$upscope", 0) == 0) {
                if (!scopes.empty()) {
                    scopes.pop_back();
                }
            }
            if (line.rfind("$var ", 0) == 0) {
                // "$var wire 8 \" a [7:0] $end" — whitespace tokens:
                // type, width, id, name (may contain spaces).
                auto end = line.find("$end");
                std::string def = line.substr(5, end - 5);
                auto token = [&def]() {
                    while (!def.empty() && def.front() == ' ') {
                        def.erase(def.begin());
                    }
                    auto p = def.find(' ');
                    auto tok = def.substr(0, p);
                    def = (p == std::string::npos) ? std::string() :
                                                 def.substr(p + 1);
                    return tok;
                };
                token(); // type
                token(); // width
                std::string id = token(); // possibly multi-char
                std::string name = def;
                if (!name.empty() && name.back() == ' ') {
                    name.pop_back();
                }
                if (!id.empty()) {
                    std::string qualified = name;
                    for (const auto& s : scopes) {
                        qualified = s + "." + qualified;
                    }
                    // Multi-valued: Verilator aliases directly-connected nets
                    // (TOP port, module port, instance port) to ONE id, so the
                    // same qualified name can be registered under several ids
                    // and one id can carry several names.
                    auto& names = id_name[id];
                    if (std::find(names.begin(), names.end(), qualified) == names.end()) {
                        names.push_back(qualified);
                    }
                }
            }
            if (line.rfind("$enddefinitions", 0) == 0) {
                in_defs = true;
            }
            continue;
        }
        if (!in_defs) {
            continue; // still in definitions
        }
        std::string id, value;
        if (!match_vcd_id(line, id_name, id, value)) {
            continue;
        }
        auto last = last_value.find(id);
        if (last != last_value.end() && last->second == value) {
            continue; // unchanged, no event
        }
        last_value[id] = value;
        // Fan one id's value out to every qualified name it carries
        // (aliased nets hold one value by construction).
        for (const auto& name : id_name.at(id)) {
            writer->write_event({
                .timestamp_ns = ts_ns,
                .signal_hierarchical_name = name,
                .value = value,
            });
        }
    }
}

}  // namespace runtime
}  // namespace devsil
