#pragma once
// src/uvm/uvm_extractor.h — UVM Testbench Extraction Bridge (IEEE 1800.2-2017)
// Parses UVM class hierarchy (uvm_test, uvm_env, uvm_agent, uvm_driver, uvm_monitor)
// and uvm_sequence_item rand fields -> SignalStimulus vectors.

#include <cstdint>
#include <string>
#include <vector>

namespace devsil {
namespace uvm {

struct UvmComponentNode {
    std::string name;
    std::string base_class;  // e.g. uvm_test, uvm_env, uvm_agent, uvm_driver, uvm_monitor
    std::string full_name;
    std::vector<std::string> children;
};

struct UvmRandField {
    std::string item_class;
    std::string field_name;
    int bit_width = 32;
};

struct SignalStimulus {
    std::string source_component;
    std::string signal_name;
    uint64_t value = 0;
    uint64_t time_ns = 0;
};

struct UvmExtractionResult {
    bool success = false;
    std::string top_test;
    std::vector<UvmComponentNode> components;
    std::vector<UvmRandField> rand_fields;
    std::vector<std::string> config_db_entries;
    std::string error_message;
};

UvmExtractionResult extract_uvm_from_file(const std::string& sv_path);
std::vector<SignalStimulus> build_stimuli_from_uvm(
    const UvmExtractionResult& extracted, uint64_t seed = 1);

}  // namespace uvm
}  // namespace devsil
