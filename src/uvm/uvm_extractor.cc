// src/uvm/uvm_extractor.cc — UVM Testbench Extraction Bridge implementation

#include "uvm_extractor.h"

#include <fstream>
#include <random>
#include <regex>
#include <sstream>
#include <unordered_set>

namespace devsil {
namespace uvm {

UvmExtractionResult extract_uvm_from_file(const std::string& sv_path) {
    UvmExtractionResult res;
    std::ifstream in(sv_path);
    if (!in.is_open()) {
        res.error_message = "Could not open UVM file: " + sv_path;
        return res;
    }

    std::ostringstream buf;
    buf << in.rdbuf();
    const std::string content = buf.str();

    const std::regex class_re(
        R"(class\s+([A-Za-z_][A-Za-z0-9_]*)\s+extends\s+([A-Za-z_][A-Za-z0-9_]*))");
    const std::regex rand_re(
        R"(rand\s+(?:logic|bit|int|reg)?\s*(?:\[(\d+):(\d+)\])?\s*([A-Za-z_][A-Za-z0-9_]*)\s*(?:\[\s*\])?\s*;)");
    const std::regex cfg_re(
        R"(uvm_config_db\s*#[^;]*::\s*(?:set|get)\s*\([^;]*,\s*\"([^\"]+)\")");

    std::unordered_set<std::string> known_uvm_classes;
    std::istringstream lines(content);
    std::string line;
    std::string current_class;

    while (std::getline(lines, line)) {
        std::smatch m;
        if (std::regex_search(line, m, class_re)) {
            const std::string cls = m[1].str();
            const std::string base = m[2].str();
            if (base.rfind("uvm_", 0) == 0 || known_uvm_classes.count(base)) {
                current_class = cls;
                known_uvm_classes.insert(cls);
                UvmComponentNode node;
                node.name = cls;
                node.base_class = base;
                node.full_name = cls;
                if (base == "uvm_test" && res.top_test.empty()) {
                    res.top_test = cls;
                }
                res.components.push_back(node);
            }
        } else if (!current_class.empty() && std::regex_search(line, m, rand_re)) {
            UvmRandField f;
            f.item_class = current_class;
            if (m[1].matched && m[2].matched) {
                int msb = std::stoi(m[1].str());
                int lsb = std::stoi(m[2].str());
                f.bit_width = std::abs(msb - lsb) + 1;
            }
            f.field_name = m[3].str();
            res.rand_fields.push_back(f);
        } else if (std::regex_search(line, m, cfg_re)) {
            res.config_db_entries.push_back(m[1].str());
        }
    }

    res.success = !res.components.empty();
    if (!res.success) {
        res.error_message = "No UVM classes found in " + sv_path;
    }
    return res;
}

std::vector<SignalStimulus> build_stimuli_from_uvm(
    const UvmExtractionResult& extracted, uint64_t seed) {
    std::vector<SignalStimulus> out;
    std::mt19937_64 rng(seed);
    uint64_t t = 0;
    for (const auto& f : extracted.rand_fields) {
        SignalStimulus s;
        s.source_component = f.item_class;
        s.signal_name = f.field_name;
        uint64_t mask = (f.bit_width >= 64) ? ~0ULL : ((1ULL << f.bit_width) - 1ULL);
        s.value = rng() & mask;
        s.time_ns = t;
        out.push_back(s);
        t += 10;
    }
    return out;
}

}  // namespace uvm
}  // namespace devsil
