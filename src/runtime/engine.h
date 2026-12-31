#pragma once
// SIM-RUNTIME-01 — Simulation engine interface (component_architecture.md §6)
// Called by: src/main.cpp orchestrator, tests/unit/simulator_test.cpp

#include <string>
#include <memory>
#include <functional>
#include <cstdint>
#include "../core/ir.h"

namespace devsil {
namespace runtime {

struct SimConfig {
    uint64_t sim_duration_ns = 1000;
    double init_value = 0.0;
    int random_seed = 0;
    // T-005: native source sim via external Verilator process.
    // Additive — existing users of the three original fields are unaffected.
    std::string source_file;   // path to SV source
    std::string top_module;    // top module name to instantiate
    std::string clock_port;    // optional DUT port toggled each cycle (empty = none)
    // T-007 Phase 4: backend selector
    std::string sim_backend;   // "native" or "verilator"; empty = report-only
    // T-011: inline coverage collection (VER-007, INF-005). When enabled the
    // native engine instruments statement hits + bit toggles and writes a
    // SQLite DB at end-of-run. Empty coverage_output = auto path.
    bool coverage_enabled = false;
    std::string coverage_output;
    // T-012: comma-separated top-level input port names to drive randomly
    // at each auto-clock posedge (requires --clock).
    std::string random_inputs;
    // T-013: interactive CLI mid-simulation debugging
    bool debug_cli = false;
    // T-022: soft memory limit (MiB) for coverage DB LRU eviction (0 = default 64 MiB)
    size_t max_memory_mib = 0;
    // T-025: 4-state (0/1/X/Z) simulation mode (default false = 2-state)
    bool enable_4state = false;
    // T-030: worker thread count for StaticPartitioner (--threads N)
    size_t num_threads = 1;
    // T-045: real runtime wiring for assertion, branch-coverage & scheduler flags
    bool enable_assert = true;
    bool no_stop_fail = false;
    bool coverage_branch = false;
    bool no_sched_zero_delay = false;
    size_t unroll_limit = 64;
};

struct SimResult {
    enum class Status { Pass, Fail, Error, Timeout, InfiniteLoop };
    Status status = Status::Error;
    uint64_t final_time_ns = 0;
    size_t total_events_processed = 0;
    size_t delta_cycles_exercised = 0;
    std::string vcd_path;
    struct CoverageStub {
        double line_coverage_pct = 0.0;
        double toggle_coverage_pct = 0.0;
        double branch_coverage_pct = 0.0;
        uint64_t branch_arms_hit = 0;
        uint64_t branch_arms_total = 0;
    } coverage;
    bool coverage_data_written = true;
    // T-016: runtime diagnostics flow through the unified funnel — engines
    // emit (DSIM-*/DUVM-*) here instead of printing to std::cerr; the final
    // reporter in main.cpp prints and derives the process exit code.
    std::vector<ir::Diagnostic> diagnostics;
};

using WaveformCallback = std::function<void(uint64_t, const std::string&, const std::string&)>;
using SimObserver = std::function<void(uint64_t, size_t, bool)>;

class ISimulationEngine {
public:
    virtual ~ISimulationEngine() = default;
    // T-007 Phase 4: populate engine state from a compiled IR unit.
    // The native engine moves modules out of `unit`; do not reuse the unit
    // after calling. Other engines no-op.
    virtual void initialize(ir::CompileUnit& unit, const std::string& top_module) {
        (void)unit;
        (void)top_module;
    }
    virtual void load_binary(const std::string& so_path) = 0;
    virtual void set_waveform_callback(WaveformCallback cb) = 0;
    virtual void set_observer(SimObserver cb) = 0;
    virtual SimResult run(const SimConfig& config) = 0;
    virtual void stop() = 0;
    // T-013: interactive CLI mid-simulation debugging
    // Commands are line-based text; implementations should handle their own
    // input buffering. Return true if the engine should pause after the
    // command, false to continue running.
    virtual bool handle_cli_command(std::string_view cmd) { (void)cmd; return false; }
    // T-014: save/restore simulation state
    // save_state() dumps current memory/register/signals to a serializable format.
    // restore_state() loads from such a format and resumes from that point.
    // Return true only if all execution state is preserved for a faithful resume;
    // otherwise report that the operation is unsupported by returning false.
    virtual bool save_state(std::string& out_json) { (void)out_json; return false; }
    virtual bool restore_state(std::string_view in_json) { (void)in_json; return false; }
};

class IWaveformWriter;

// Factory function declarations
std::unique_ptr<ISimulationEngine> create_simulator();
// T-005 — Verilator external-process engine. GPL boundary: shells out to the
// verilator binary; no Verilator headers or objects are linked into DevSil.
std::unique_ptr<ISimulationEngine> create_verilator_simulator(
    IWaveformWriter* writer = nullptr);
// T-007 — native GPL-free engine (in-process delta-cycle scheduler).
std::unique_ptr<ISimulationEngine> create_native_simulator(
    IWaveformWriter* writer = nullptr);

}  // namespace runtime
}  // namespace devsil
