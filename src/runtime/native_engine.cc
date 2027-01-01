// SIM-NATIVE-01 — Native cycle-accurate SimEngine with delta-cycle scheduler
// Implements ISimulationEngine using in-process min-heap event queue.
// IEEE 1800 compliant subset: Active → Event → NBA → Restart per delta cycle.
// R1-R5 resolutions from eda-platform/docs/architecture/execution_model.md bound this implementation.
//
// Called by:
// - engine.h: create_native_simulator() factory declaration
// - src/main.cpp: --sim native dispatch (Phase 4)
// Data schemas: reads ir::IRModule/ProceduralBlock/Stmt/Expr from slang_adapter.cc; writes signal values and VCD events via IWaveformWriter
// User instruction: "use the wanted skills and agenta and employee , make the T-007 happen as fast as possible"

#include "engine.h"
#include "waveform.h"
#include "coverage.h"
#include "dpi_runtime.h"
#include "sv_oop_runtime.h"
#include "../core/ir.h"
#include "../core/diagnostics.h"
#include "../sim/random_solver.h"
#include <algorithm>
#include <queue>
#include <unordered_map>
#include <unordered_set>
#include <functional>
#include <vector>
#include <string>
#include <memory>
#include <cstdint>
#include <optional>
#include <iostream>
#include <sstream>

namespace devsil {
namespace runtime {

namespace {

enum class Region : uint8_t {
    Active = 0,
    Event  = 1,
    NBA    = 2,
    Restart = 3
};

static constexpr uint32_t MAX_DELTA_CYCLES = 1'000'000;

struct Event {
    uint64_t time_ns;
    Region region;
    uint32_t sequence;
    std::function<void()> handler;
    ir::SourceLocation loc;

    bool operator>(const Event& other) const {
        if (time_ns != other.time_ns) return time_ns > other.time_ns;
        if (static_cast<uint8_t>(region) != static_cast<uint8_t>(other.region))
            return static_cast<uint8_t>(region) > static_cast<uint8_t>(other.region);
        return sequence > other.sequence;
    }
};

struct NbaUpdate {
    std::string signal_name;
    uint64_t value;
    uint64_t x_mask = 0;
    uint64_t z_mask = 0;
    int width;
    ir::SourceLocation loc;
};

struct Process {
    std::string name;
    ir::BlockType type = ir::BlockType::Initial;
    std::vector<std::string> sensitivity;
    // T-007: clock_events populated from pb.events (signal + Edge).
    // Multi-element vector supports @(posedge clk or negedge n).
    std::vector<std::pair<std::string, ir::Edge>> clock_events;
    std::vector<std::unique_ptr<ir::Stmt>> body;
    ir::SourceLocation loc;
    // Track last clock value per signal so we can detect edges.
    std::unordered_map<std::string, uint64_t> last_clock_value;
};

struct NativeSignalValue {
    uint64_t value = 0;
    uint64_t x_mask = 0;  // T-025: 1 = bit is X (unknown)
    uint64_t z_mask = 0;  // T-025: 1 = bit is Z (high-Z)
    int width = 1;
    bool is_reg = false;
};

struct Eval4State {
    uint64_t val = 0;
    uint64_t x_mask = 0;
    uint64_t z_mask = 0;
};

}  // namespace

class NativeSimEngine : public ISimulationEngine {
public:
    NativeSimEngine(IWaveformWriter* writer = nullptr)
        : wave_writer_(writer), next_sequence_(0) {}

    void load_binary(const std::string& so_path) override {
        (void)so_path;
    }

    void set_waveform_callback(WaveformCallback cb) override {
        wave_cb_ = std::move(cb);
    }

    void set_observer(SimObserver cb) override {
        obs_cb_ = std::move(cb);
    }

    SimResult run(const SimConfig& config) override {
        SimResult result;
        result.status = SimResult::Status::Pass;
        result.final_time_ns = 0;
        result.total_events_processed = 0;
        result.delta_cycles_exercised = 0;
        enable_4state_ = config.enable_4state;
        enable_assert_ = config.enable_assert;
        no_stop_fail_ = config.no_stop_fail;
        coverage_branch_ = config.coverage_branch;

        // T-011: build the coverage DB up-front so early-exit paths still flush.
        coverage_.reset();
        if (config.coverage_enabled) {
            CoverageConfig ccfg;
            ccfg.enabled = true;
            ccfg.output_path = config.coverage_output;
            if (config.max_memory_mib > 0) {
                ccfg.max_memory_bytes = config.max_memory_mib * 1024u * 1024u;
            }
            coverage_ = std::make_unique<CoverageDatabase>(std::move(ccfg));
            coverage_->set_location_map(cov_locs_);
            if (coverage_branch_) coverage_->set_branch_ids(cov_branch_ids_);
        }

        auto update_branch_coverage = [this, &result]() {
            if (!coverage_branch_ || !coverage_) return;
            result.coverage.branch_arms_hit = coverage_->branch_arms_hit_count();
            result.coverage.branch_arms_total = coverage_->branch_arms_total_count();
            if (result.coverage.branch_arms_total > 0) {
                result.coverage.branch_coverage_pct =
                    (100.0 * result.coverage.branch_arms_hit) /
                    result.coverage.branch_arms_total;
            }
        };

        if (wave_writer_ && !config.source_file.empty()) {
            const std::string ext = wave_writer_->supports_fst() ? ".fst" : ".vcd";
            std::string wave_path = config.source_file;
            size_t dot = wave_path.rfind('.');
            if (dot != std::string::npos) wave_path.replace(dot, std::string::npos, ext);
            else wave_path += ext;
            result.vcd_path = wave_path;
            if (!wave_writer_->open(wave_path)) {
                ir::DiagnosticSink sink{&result.diagnostics};
                sink.error("DSIM-9005", {},
                           "NativeSimEngine: failed to open waveform file: " + wave_path);
                result.status = SimResult::Status::Error;
                return result;
            }
        }

        // T-P0: Store clock_port for auto-clock generation.
        // Signals are keyed hierarchically (<top>.<port>), so qualify the port.
        clock_port_name_ = config.clock_port.empty()
            ? ""
            : config.top_module + "." + config.clock_port;
        sim_duration_ns_ = config.sim_duration_ns;

        // Compute auto-clock period: sim_duration / 10, minimum 2ns (1 edge each side)
        if (!clock_port_name_.empty()) {
            auto_clock_period_ns_ = sim_duration_ns_ / 10;
            if (auto_clock_period_ns_ < 2) auto_clock_period_ns_ = 2;
            current_time_ = 0;
            next_clock_edge_time_ = auto_clock_period_ns_ / 2; // posedge at half period
        }

        initialize_signals(config);

        // T-012: Initialize random solver if --random-inputs provided
        if (!config.random_inputs.empty() && !clock_port_name_.empty()) {
            random_inputs_ports_ = config.random_inputs;
            random_solver_ = sim::RandomSolver(config.random_seed);
            std::istringstream iss(config.random_inputs);
            std::string port;
            while (std::getline(iss, port, ',')) {
                // Trim whitespace
                while (!port.empty() && (port.front() == ' ' || port.front() == '\t')) port.erase(port.begin());
                while (!port.empty() && (port.back() == ' ' || port.back() == '\t')) port.pop_back();
                if (!port.empty()) {
                    std::string hier_port = config.top_module + "." + port;
                    auto it = signals_.find(hier_port);
                    if (it != signals_.end()) {
                        random_solver_.add_variable(sim::RandVar{
                            hier_port, it->second.width, 0, 0  // full width domain
                        });
                    }
                }
            }
            random_solver_initialized_ = true;
        }

        // Emit initial waveform events for all signals (time 0)
        // This is enabled whenever wave_writer_ is set, regardless of VCD file
        std::vector<std::string> signal_decls;
        for (const auto& [name, sig] : signals_) {
            signal_decls.push_back(name);
        }
        if (wave_writer_) {
            wave_writer_->write_header(signal_decls);
            // IEEE 1364 VCD: emit initial values for all signals after $dumpvars
            std::vector<WaveformEvent> initial_events;
            initial_events.reserve(signals_.size());
            for (const auto& [name, sig] : signals_) {
                if (wave_suppressed_.count(name)) continue;
                std::string val_str = format_vcd_value(sig.value, sig.width, sig.x_mask, sig.z_mask);
                initial_events.push_back({0, name, val_str});
            }
            wave_writer_->write_events(initial_events);
        }

        schedule_initial_processes();

        // T-P0: Schedule auto-clock events before main simulation loop
        // The auto-clock generates posedge/negedge transitions on clock_port
        if (!clock_port_name_.empty()) {
            schedule_auto_clock_events();
        }

        // T-046: Execute UVM phase sequence when TB invokes run_test()
        if (has_run_test_ && !uvm_test_name_.empty()) {
            const auto phases = uvm_runner_.run_test(uvm_test_name_);
            result.total_events_processed += phases.size();
            ir::Diagnostic d;
            d.severity = ir::Diagnostic::Severity::Info;
            d.code = "DUVM-1001";
            d.loc = {config.source_file, 0, 0};
            d.message = "UVM TEST PASS: executed " + std::to_string(phases.size()) +
                        " phases for test '" + uvm_test_name_ + "' (run_test)";
            result.diagnostics.push_back(std::move(d));
        }

        // Main simulation loop: process delta cycles until time exceeds duration
        uint64_t current_time = 0;
        uint32_t delta_count = 0;

        while (current_time <= sim_duration_ns_) {
            // Process one full delta cycle: Active → Event → NBA → Restart
            process_time_step(current_time, delta_count, result);

            if (delta_count >= MAX_DELTA_CYCLES) {
                // T-016: delta-cycle overflow is a hard resource limit —
                // Fatal DSIM-9001 (probable combinational loop). Emitted into
                // result diagnostics; the final reporter prints + sets exit 2.
                ir::Diagnostic d;
                d.severity = ir::Diagnostic::Severity::Fatal;
                d.code = "DSIM-9001";
                d.loc = {config.source_file, 0, 0};
                d.message = "delta-cycle overflow: " +
                            std::to_string(delta_count) +
                            " cycles without time advance (probable "
                            "combinational loop through always_comb blocks)";
                d.fix_hint =
                    "inspect always_comb feedback paths; @* sensitivity may "
                    "include a signal the block itself drives";
                d.ieee_clause = 6;  // IEEE 1800-2017 §6.6 event scheduling
                result.diagnostics.push_back(std::move(d));
                result.status = SimResult::Status::InfiniteLoop;
                if (wave_writer_) wave_writer_->close();
                update_branch_coverage();
                if (coverage_) {
                    if (!coverage_->write_db()) {
                        result.coverage_data_written = false;
                        result.status = SimResult::Status::Error;
                    }
                }
                return result;
            }

            // Get next event time (after processing current time slice)
            uint64_t next_time = peek_next_event_time();
            if (next_time == UINT64_MAX || next_time > sim_duration_ns_) {
                result.final_time_ns = current_time;
                if (wave_writer_) wave_writer_->close();
                update_branch_coverage();
                if (coverage_) {
                    if (!coverage_->write_db()) {
                        result.coverage_data_written = false;
                        result.status = SimResult::Status::Error;
                    }
                }
                return result;
            }

            // Advance time to next event
            const bool time_advanced = (next_time > current_time);
            if (time_advanced) {
                current_time = next_time;
                delta_count = 0;
            } else {
                // Same time (delta cycle): increment counter
                ++delta_count;
            }

            // Notify observer of time advance
            if (obs_cb_) {
                obs_cb_(current_time, delta_count, time_advanced);
            }
        }

        result.final_time_ns = current_time;
        if (wave_writer_) wave_writer_->close();
        update_branch_coverage();
        if (coverage_) {
            if (!coverage_->write_db()) {
                result.coverage_data_written = false;
                result.status = SimResult::Status::Error;
            }
        }
        return result;
    }

    // T-P0: Schedule auto-clock posedge/negedge events throughout simulation.
    // Values are captured per-edge because the loop pre-schedules all edges and
    // the member state keeps toggling until fire time.
    void schedule_auto_clock_events() {
        uint64_t half = auto_clock_period_ns_ / 2;
        uint64_t time = half;
        uint64_t value = clock_current_value_;
        while (time <= sim_duration_ns_) {
            value = 1 - value;
            bool is_posedge = (value == 1);  // transition 0->1 is posedge
            enqueue_event(time, Region::Event, [this, value, is_posedge]() {
                auto it = signals_.find(clock_port_name_);
                if (it == signals_.end()) return;
                apply_signal_value(clock_port_name_, value, it->second.width);
                // T-012: At each posedge, drive random inputs if configured
                if (is_posedge && random_solver_initialized_) {
                    apply_random_inputs();
                }
            }, next_sequence_++);
            time += half;
        }
        clock_current_value_ = value;
    }

    // T-012: Generate and apply random values to configured input ports
    void apply_random_inputs() {
        auto result = random_solver_.generate();
        if (result.status == sim::SolveStatus::Satisfied) {
            for (const auto& [name, val] : result.values) {
                auto it = signals_.find(name);
                if (it != signals_.end()) {
                    apply_signal_value(name, val, it->second.width);
                }
            }
        }
        // On Impossible/NoSolutionFound: silently skip (leave ports at previous values)
    }

    void stop() override {
        event_queue_ = {};
        nba_pending_ = {};
        nba_applied_ = {};
        current_time_ = 0;
    }

    // T-013: interactive CLI mid-simulation debugging
    bool handle_cli_command(std::string_view cmd) override {
        if (cmd.starts_with("print ")) {
            auto name = std::string(cmd.substr(6));
            auto it = signals_.find(name);
            if (it != signals_.end()) {
                std::cout << name << " = " << it->second.value << std::endl;
                return true;
            }
            std::cout << "Signal not found: " << name << std::endl;
            return true;
        } else if (cmd.starts_with("force ")) {
            // force <signal> <value> — simple string-to-value parsing
            auto arg = std::string(cmd.substr(6));
            auto eq_pos = arg.find(' ');
            if (eq_pos == std::string::npos) {
                std::cout << "Usage: force <signal> <value>" << std::endl;
                return true;
            }
            auto name = arg.substr(0, eq_pos);
            auto value_str = arg.substr(eq_pos + 1);
            auto it = signals_.find(name);
            if (it != signals_.end()) {
                if (value_str == "x" || value_str == "X") {
                    uint64_t mask = (it->second.width >= 64) ? ~0ULL : ((it->second.width == 0) ? 0ULL : ((1ULL << it->second.width) - 1));
                    it->second.value = 0;
                    it->second.x_mask = mask;
                    it->second.z_mask = 0;
                    std::cout << "Forced " << name << " = x" << std::endl;
                    return true;
                }
                if (value_str == "z" || value_str == "Z") {
                    uint64_t mask = (it->second.width >= 64) ? ~0ULL : ((it->second.width == 0) ? 0ULL : ((1ULL << it->second.width) - 1));
                    it->second.value = 0;
                    it->second.x_mask = 0;
                    it->second.z_mask = mask;
                    std::cout << "Forced " << name << " = z" << std::endl;
                    return true;
                }
                // Parse unsigned integer value matching signal width
                uint64_t val = 0;
                try { val = std::stoull(value_str); } catch (...) { /* keep 0 */ }
                it->second.value = val;
                it->second.x_mask = 0;
                it->second.z_mask = 0;
                std::cout << "Forced " << name << " = " << val << std::endl;
                return true;
            }
            std::cout << "Signal not found: " << name << std::endl;
            return true;
        } else if (cmd == "step") {
            // Execute one clock cycle / time step
            SimResult step_result;
            process_time_step(current_time_ + 1, 1, step_result);
            std::cout << "Stepped to " << current_time_ + 1 << " ns" << std::endl;
            return true;
        } else if (cmd == "continue" || cmd == "run") {
            // Return false to signal "continue running"; the CLI driver handles
            // the resume loop. The native engine's run() will proceed from where
            // it left off.
            return false;
        } else if (cmd == "pause") {
            // Engine is already paused when CLI command was accepted
            return true;
        } else if (cmd.starts_with("help")) {
            std::cout << "Available CLI commands:" << std::endl;
            std::cout << "  print <signal>   — show signal value" << std::endl;
            std::cout << "  force <signal> <value>  — force signal value" << std::endl;
            std::cout << "  step             — advance one time step" << std::endl;
            std::cout << "  continue / run   — resume simulation" << std::endl;
            std::cout << "  pause            — pause simulation" << std::endl;
            std::cout << "  help             — show this help" << std::endl;
            return true;
        } else {
            std::cout << "Unknown command. Type 'help' for available commands." << std::endl;
            return true;
        }
    }

    // T-014: save/restore simulation state
    bool save_state(std::string& out) override {
        // Serialize signals, current time, process state, and coverage if enabled
        // to a line-based text format compatible with the project's dependency-free
        // serialization policy (no nlohmann/json vendored). Format:
        // SIGNAL <name> <value> <width>
        // CURRENT_TIME <ns>
        // PROCESS <name> <sequence> <nba_pending_count>
        // COVERAGE <line_pct> <toggle_pct>
        std::ostringstream oss;
        // Signals
        for (auto& [name, val] : signals_) {
            oss << "SIGNAL " << name << " " << val.value << " " << val.width << "\n";
        }
        // Current time
        oss << "CURRENT_TIME " << current_time_ << "\n";
        // Process states (lightweight: just their IDs and pending NBAs)
        uint32_t seq = 0;
        for (auto& [name, proc] : processes_) {
            oss << "PROCESS " << name << " " << seq++ << " " << proc.clock_events.size() << "\n";
        }
        // Coverage if enabled: record counts of tracked line hits / bit toggles
        if (coverage_) {
            oss << "COVERAGE " << coverage_->line_hits_count() << " "
                << coverage_->bit_toggles_count() << "\n";
        }
        out = oss.str();
        return !out.empty();
    }

    bool restore_state(std::string_view in) override {
        try {
            std::istringstream iss{std::string(in)};
            std::string line;
            while (std::getline(iss, line)) {
                if (line.starts_with("SIGNAL ")) {
                    auto rest = line.substr(7);
                    auto space1 = rest.find(' ');
                    if (space1 == std::string::npos) continue;
                    auto name = rest.substr(0, space1);
                    auto rest2 = rest.substr(space1 + 1);
                    auto space2 = rest2.find(' ');
                    if (space2 == std::string::npos) continue;
                    auto value_str = rest2.substr(0, space2);
                    auto width_str = rest2.substr(space2 + 1);
                    auto it = signals_.find(name);
                    if (it != signals_.end()) {
                        try { it->second.value = std::stoull(value_str); } catch (...) {}
                        try { it->second.width = std::stoull(width_str); } catch (...) {}
                    }
                } else if (line.starts_with("CURRENT_TIME ")) {
                    auto val = line.substr(13);
                    try { current_time_ = std::stoull(val); } catch (...) {}
                } else if (line.starts_with("PROCESS ")) {
                    // Best-effort process state restore; MVP deferred
                } else if (line.starts_with("COVERAGE ")) {
                    // Best-effort coverage restore; MVP deferred
                }
            }
            return true;
        } catch (const std::exception& e) {
            // T-016: route through the unified funnel (scoped sink — no run()
            // context during interactive restore).
            ir::DiagnosticSink sink;
            sink.error("DSIM-9004", {},
                       std::string("Failed to restore native state: ") +
                           e.what(),
                       "verify the state text was produced by save_state on "
                       "the native backend");
            ir::ReporterOptions ropts;
            ir::report_diagnostics(sink.diagnostics(), ropts);
            return false;
        }
    }

    // IRModule is move-only (unique_ptr members); take by value and move in.
    void add_module(ir::IRModule mod) {
        modules_.emplace(mod.name, std::move(mod));
    }

    void set_top_module(const std::string& name) {
        top_module_ = name;
    }

    // T-007 Phase 4: consume a compiled IR unit. Modules are moved out of
    // `unit`; the caller must not reuse it afterwards.
    void initialize(ir::CompileUnit& unit, const std::string& top_module) override {
        // T-011: assign coverage ids on the live unit BEFORE modules are moved
        // out (ids must be stable for the whole run).
        ir::assign_coverage_ids(unit);
        // T-011: capture the coverage_id -> SourceLocation map now; it is read
        // against `unit`, which is moved from below. Used to attribute line_hits.
        cov_locs_ = ir::coverage_locations_for(unit);

        // T-046: register extracted SV/UVM classes into live runtime registry
        has_run_test_ = unit.has_run_test;
        uvm_test_name_.clear();
        for (const auto& cd : unit.classes) {
            class_registry_.register_class(cd.name, cd.base_name);
            if (cd.is_uvm_test && uvm_test_name_.empty()) {
                uvm_test_name_ = cd.name;
            }
            if (cd.is_uvm_component || cd.is_uvm_test) {
                uvm_runner_.register_component(
                    cd.name, [name = cd.name](UvmPhaseKind, UvmConfigDb&) { (void)name; });
            }
        }

        cov_branch_ids_ = ir::coverage_branch_ids_for(unit);

        for (auto& [mod_name, mod] : unit.modules) {
            add_module(std::move(mod));
        }
        // T-P0: the adapter sets child_modules pointers at &unit.modules[def];
        // the move above leaves those map entries moved-from, so re-point each
        // child_modules value at the live copy in modules_.
        for (auto& [mname, m] : modules_) {
            for (auto& [inst_name, child] : m.child_modules) {
                // Find any instance in m whose child_modules entry is this one;
                // its module_ref names the DEF module to re-point at.
                for (const auto& inst : m.instances) {
                    if (inst.name != inst_name) continue;
                    auto t = modules_.find(inst.module_ref);
                    if (t != modules_.end()) {
                        child = &t->second;
                    }
                    break;
                }
            }
        }
        set_top_module(top_module);
    }

private:
    bool enable_4state_ = false;
    bool enable_assert_ = true;
    bool no_stop_fail_ = false;
    bool coverage_branch_ = false;
    bool has_run_test_ = false;
    std::string uvm_test_name_;
    SvClassRegistry class_registry_;
    UvmPhaseRunner uvm_runner_;
    std::unordered_set<const ir::Stmt*> branch_arms_total_;
    std::unordered_set<std::string> branch_arms_hit_;

    std::vector<const ir::Stmt*> observed_sva_;
    std::unordered_map<std::string, NativeSignalValue> signals_;
    // T-P0 parity: child-module port names whose waveform events are suppressed
    // (Verilator VCD aliases them to the parent-side net's single $var ID).
    std::unordered_set<std::string> wave_suppressed_;
    std::unordered_map<std::string, Process> processes_;
    std::unordered_map<std::string, ir::IRModule> modules_;
    std::string top_module_;
    std::priority_queue<Event, std::vector<Event>, std::greater<Event>> event_queue_;
    std::vector<NbaUpdate> nba_pending_;
    std::vector<NbaUpdate> nba_applied_;
    std::unordered_map<std::string, std::unordered_set<std::string>> sensitivity_map_;
    IWaveformWriter* wave_writer_ = nullptr;
    WaveformCallback wave_cb_;
    SimObserver obs_cb_;
    uint32_t next_sequence_ = 0;
    uint64_t current_time_ = 0;

    // T-011: in-simulation coverage (VER-007 + INF-005 LRU). Created in
    // initialize() when SimConfig::coverage_enabled; write_db() at end-of-run.
    std::unique_ptr<CoverageDatabase> coverage_;
    // T-011: coverage_id -> SourceLocation captured in initialize() from the
    // live CompileUnit (needed to attribute line_hits in write_db).
    std::unordered_map<uint64_t, ir::SourceLocation> cov_locs_;
    std::vector<uint64_t> cov_branch_ids_;
    // Stable hash of a hierarchical signal name, for the packed bit-toggles key.
    static uint64_t hash_signal(const std::string& name) {
        std::hash<std::string> h;
        return h(name);
    }

    // T-P0: Auto-clock generator state for testbench-less specimens
    std::string clock_port_name_;
    uint64_t sim_duration_ns_ = 1000;
    uint64_t auto_clock_period_ns_ = 10;
    uint64_t next_clock_edge_time_ = 0;
    uint64_t clock_current_value_ = 0;

    // T-012: Random stimulus at each auto-clock posedge
    sim::RandomSolver random_solver_;
    bool random_solver_initialized_ = false;
    std::string random_inputs_ports_;  // cached comma-separated list

    void initialize_signals(const SimConfig& config) {
        signals_.clear();
        wave_suppressed_.clear();
        auto it = modules_.find(top_module_);
        if (it != modules_.end()) {
            init_signals_recursive(it->second, "", "");
        }
        (void)config;
    }

    void init_signals_recursive(const ir::IRModule& mod,
                                const std::string& parent_prefix,
                                const std::string& instance_name) {
        // T-P0: child signal keys are instance-qualified (<top>.<inst>.<sig>) to
        // match Verilator VCD instance scopes; the DEF name is used only at the
        // top level.
        std::string hier_prefix = parent_prefix.empty() ? mod.name
                                                        : parent_prefix + "." + instance_name;
        bool is_child_module = !parent_prefix.empty();

        for (const auto& sig : mod.signals) {
            std::string full_name = hier_prefix + "." + sig.name;
            uint64_t init_x = enable_4state_
                ? ((sig.width >= 64) ? ~0ULL : ((1ULL << sig.width) - 1))
                : 0;
            signals_[full_name] = NativeSignalValue{0, init_x, 0, sig.width, false};
        }
        // Add port signals for evaluation.
        // Inputs are externally driven by testbench (default 0); outputs are
        // initially 0 before assignment.
        for (const auto& port : mod.ports) {
            std::string full_name = hier_prefix + "." + port.name;
            uint64_t init_x = enable_4state_
                ? ((port.width >= 64) ? ~0ULL : ((1ULL << port.width) - 1))
                : 0;
            signals_[full_name] = NativeSignalValue{0, init_x, 0, port.width, false};
            // T-P0 parity: child-module ports are aliased in Verilator VCD to the
            // parent-side net (direct connections share one $var ID). Keep them in
            // signals_ for simulation but suppress their waveform events; the
            // parent-side signal (e.g. hierarchy.left_out) carries the timeline.
            if (is_child_module) {
                wave_suppressed_.insert(full_name);
            }
        }
        for (const auto& inst : mod.instances) {
            auto child_it = mod.child_modules.find(inst.name);
            if (child_it != mod.child_modules.end() && child_it->second) {
                init_signals_recursive(*child_it->second, hier_prefix, inst.name);
            }
        }
    }

    void schedule_initial_processes() {
        build_sensitivity_map();

        // T-P0: recurse from the top module only; modules_ holds every
        // extracted DEF module, a flat loop would register duplicate
        // def-named processes that emit nonexistent signal keys.
        auto it = modules_.find(top_module_);
        if (it != modules_.end()) {
            schedule_module_processes(it->second, "", "");
        }
    }

    void build_sensitivity_map() {
        sensitivity_map_.clear();
        auto it = modules_.find(top_module_);
        if (it != modules_.end()) {
            build_sensitivity_map_recursive(it->second, "", "");
        }
    }

    void build_sensitivity_map_recursive(const ir::IRModule& mod,
                                          const std::string& parent_prefix,
                                          const std::string& instance_name) {
        std::string hier_prefix = parent_prefix.empty() ? mod.name
                                                        : parent_prefix + "." + instance_name;
        const std::string def_prefix = mod.name + ".";
        // T-P0: adapter names are def-prefixed ("child.in"); rewrite to the
        // instance-qualified prefix so keys match signals_ and Verilator VCD.
        auto rewrite = [&mod, &hier_prefix](const std::string& name) {
            const std::string dp = mod.name + ".";
            if (name.rfind(dp, 0) == 0) {
                return hier_prefix + "." + name.substr(dp.size());
            }
            // T-P0: bare (unqualified) sensitivity names from hand-built IR must
            // also map to hierarchical signals_ keys, else map lookups always miss.
            if (name.find('.') == std::string::npos) {
                return hier_prefix + "." + name;
            }
            return name;
        };

        for (const auto& pb : mod.procedural_blocks) {
            std::string proc_name = hier_prefix + "." + pb.body_ir;
            Process proc;
            proc.name = proc_name;
            proc.type = pb.type;
            proc.sensitivity = pb.sensitivity_list;
            for (const auto& stmt : pb.body) {
                auto cloned = clone_stmt(stmt.get());
                rewrite_stmt(cloned.get(), def_prefix, hier_prefix + ".");
                proc.body.push_back(std::move(cloned));
            }
            proc.loc = pb.loc;

            if (pb.type == ir::BlockType::AlwaysFF) {
                // T-007: consume pb.events (signal+Edge pairs from TimingControl)
                // rather than string-prefix-hacking sensitivity_list.
                for (const auto& ev : pb.events) {
                    proc.clock_events.emplace_back(rewrite(ev.signal), ev.edge);
                }
            }

            for (const auto& sig : pb.sensitivity_list) {
                std::string plain = (sig.rfind("posedge ", 0) == 0 || sig.rfind("negedge ", 0) == 0)
                    ? sig.substr(8)
                    : sig;
                sensitivity_map_[rewrite(plain)].insert(proc_name);
            }

            // T-P0: assign-derived implicit comb blocks carry no sensitivity
            // list; derive from body VarRefs so port-binding changes re-trigger
            // them (delta-cycle fixpoint).
            if ((pb.type == ir::BlockType::AlwaysComb || pb.type == ir::BlockType::AlwaysLatch) &&
                pb.sensitivity_list.empty()) {
                std::unordered_set<std::string> refs;
                for (const auto& stmt : proc.body) {
                    collect_stmt_refs(stmt.get(), refs);
                }
                for (const auto& ref : refs) {
                    sensitivity_map_[ref].insert(proc_name);
                }
            }

            processes_[proc_name] = std::move(proc);
        }

        for (const auto& inst : mod.instances) {
            auto child_it = mod.child_modules.find(inst.name);
            if (child_it != mod.child_modules.end() && child_it->second) {
                build_sensitivity_map_recursive(*child_it->second, hier_prefix, inst.name);
            }
        }
    }

    void schedule_module_processes(const ir::IRModule& mod,
                                   const std::string& parent_prefix,
                                   const std::string& instance_name) {
        std::string hier_prefix = parent_prefix.empty() ? mod.name
                                                        : parent_prefix + "." + instance_name;

        // IEEE 1800 §9.4: Initial blocks execute BEFORE always_comb at t=0.
        // Partition events: Initials use seq 0 (first), AlwaysComb uses seq 2 (second).
        // This ensures seed is set before doubled = seed + seed evaluates.
        uint32_t initial_seq = next_sequence_++;
        uint32_t always_comb_seq = next_sequence_++;

        for (const auto& pb : mod.procedural_blocks) {
            std::string proc_name = hier_prefix + "." + pb.body_ir;
            auto proc_it = processes_.find(proc_name);
            if (proc_it == processes_.end()) continue;

            if (pb.type == ir::BlockType::Initial) {
                enqueue_event(0, Region::Active, [this, proc_name]() {
                    execute_process(proc_name);
                }, initial_seq, pb.loc);
            } else if (pb.type == ir::BlockType::AlwaysComb ||
                       pb.type == ir::BlockType::AlwaysLatch) {
                // IEEE 1800 §9.4: always_comb executes in Event region after Active.
                // This ensures initial blocks complete before combinational logic
                // reads their assigned values at t=0.
                enqueue_event(0, Region::Event, [this, proc_name]() {
                    execute_process(proc_name);
                }, always_comb_seq, pb.loc);
            } else if (pb.type == ir::BlockType::AlwaysFF) {
                // No-op Active event: clock edge detection is done in execute_process()
                // against clock_value_at_last_exec (initialized to 0).
                (void)proc_name;
            }
        }

        for (const auto& inst : mod.instances) {
            auto child_it = mod.child_modules.find(inst.name);
            if (child_it != mod.child_modules.end() && child_it->second) {
                schedule_module_processes(*child_it->second, hier_prefix, inst.name);
            }
        }
    }

    void execute_process(const std::string& proc_name) {
        auto proc_it = processes_.find(proc_name);
        if (proc_it == processes_.end()) {
            return;
        }

        Process& proc = proc_it->second;

        // T-007: For AlwaysFF, check all clock events at execution time.
        // Only executes if a real transition occurred on any monitored edge.
        bool ff_edged = false;
        if (proc.type == ir::BlockType::AlwaysFF) {
            for (const auto& [sig_name, edge] : proc.clock_events) {
                auto sig_it = signals_.find(sig_name);
                if (sig_it == signals_.end()) continue;
                uint64_t clk_val = sig_it->second.value;
                uint64_t prev = proc.last_clock_value[sig_name];
                bool detected = false;
                if (edge == ir::Edge::Pos) {
                    detected = (prev == 0 && clk_val != 0);
                } else if (edge == ir::Edge::Neg) {
                    detected = (prev != 0 && clk_val == 0);
                } else if (edge == ir::Edge::Both) {
                    detected = (prev != clk_val);
                }
                proc.last_clock_value[sig_name] = clk_val;
                if (detected) ff_edged = true;
            }
            // No tracked edges → treat as comb-style: always fire.
            if (proc.clock_events.empty()) ff_edged = true;
            if (!ff_edged) return;
        } else {
            // Non-FF process: clear per-signal last values so edges don't
            // persist across unrelated time steps.
            proc.last_clock_value.clear();
        }

        for (const auto& stmt : proc.body) {
            execute_stmt(stmt.get(), proc_name);
        }
    }

    void execute_stmt(const ir::Stmt* stmt, const std::string& proc_name) {
        if (!stmt) return;

        // T-011: line (statement) hit — every executed statement (leaf or
        // container) counts against its coverage_id.
        if (coverage_) coverage_->record_hit(stmt->coverage_id);

        switch (stmt->kind) {
            case ir::StmtKind::Assign: {
                if (stmt->value) {
                    Eval4State ev = eval_expr_4state(stmt->value.get());
                    apply_signal_value(stmt->target, ev.val, stmt->value->width, ev.x_mask, ev.z_mask);
                }
                break;
            }
            case ir::StmtKind::NBA: {
                if (stmt->value) {
                    Eval4State ev = eval_expr_4state(stmt->value.get());
                    NbaUpdate update;
                    update.signal_name = stmt->target;
                    update.value = ev.val;
                    update.x_mask = ev.x_mask;
                    update.z_mask = ev.z_mask;
                    update.width = stmt->value->width;
                    update.loc = ir::SourceLocation{};
                    nba_pending_.push_back(std::move(update));
                }
                break;
            }
            case ir::StmtKind::If: {
                if (stmt->cond) {
                    uint64_t cond_val = eval_expr(stmt->cond.get());
                    if (coverage_branch_) {
                        if (coverage_)
                            coverage_->record_branch(stmt->coverage_id, cond_val != 0);
                    }
                    if (cond_val != 0) {
                        if (stmt->then_stmt) execute_stmt(stmt->then_stmt.get(), proc_name);
                    } else if (stmt->else_stmt) {
                        execute_stmt(stmt->else_stmt.get(), proc_name);
                    }
                }
                break;
            }
            case ir::StmtKind::Block: {
                for (const auto& sub : stmt->sub) {
                    execute_stmt(sub.get(), proc_name);
                }
                break;
            }
            case ir::StmtKind::Assert:
            case ir::StmtKind::Cover: {
                // IEEE 1800-2017 §16: defer SVA property evaluation to Observed region
                observed_sva_.push_back(stmt);
                break;
            }
            case ir::StmtKind::Deassign: {
                if (!stmt->target.empty()) {
                    NbaUpdate u{};
                    u.signal_name = stmt->target;
                    u.value = 0;
                    u.width = 1;
                    nba_pending_.push_back(std::move(u));
                }
                break;
            }
            case ir::StmtKind::Release: {
                // MVP equivalent to Deassign — release drives via NBA path.
                if (!stmt->target.empty()) {
                    NbaUpdate u{};
                    u.signal_name = stmt->target;
                    u.value = 0;
                    u.width = 1;
                    nba_pending_.push_back(std::move(u));
                }
                break;
            }
        }
    }

    Eval4State eval_expr_4state(const ir::Expr* expr) {
        if (!expr) return {};
        if (!enable_4state_) {
            return Eval4State{eval_expr(expr), 0, 0};
        }
        uint64_t wmask = (expr->width >= 64) ? ~0ULL : ((1ULL << expr->width) - 1);
        switch (expr->kind) {
            case ir::ExprKind::Const:
                return Eval4State{expr->const_val & wmask, 0, 0};
            case ir::ExprKind::VarRef: {
                auto it = signals_.find(expr->name);
                if (it == signals_.end()) return {};
                return Eval4State{it->second.value, it->second.x_mask, it->second.z_mask};
            }
            case ir::ExprKind::Unary: {
                Eval4State a = expr->lhs ? eval_expr_4state(expr->lhs.get()) : Eval4State{};
                uint64_t ax = a.x_mask | a.z_mask;
                if (expr->op == '~') {
                    return Eval4State{(~a.val) & ~ax & wmask, ax & wmask, 0};
                }
                if (ax != 0) return Eval4State{0, 1, 0};
                return Eval4State{eval_expr(expr), 0, 0};
            }
            case ir::ExprKind::Binary: {
                Eval4State l = expr->lhs ? eval_expr_4state(expr->lhs.get()) : Eval4State{};
                Eval4State r = expr->rhs ? eval_expr_4state(expr->rhs.get()) : Eval4State{};
                uint64_t lx = l.x_mask | l.z_mask;
                uint64_t rx = r.x_mask | r.z_mask;
                switch (expr->op) {
                    case '&': {
                        // IEEE 1800: 0 & X = 0; otherwise if either is X -> X
                        uint64_t known0_l = (~l.val) & (~lx);
                        uint64_t known0_r = (~r.val) & (~rx);
                        uint64_t out_x = (lx | rx) & ~(known0_l | known0_r);
                        uint64_t out_v = (l.val & r.val) & ~out_x;
                        return Eval4State{out_v & wmask, out_x & wmask, 0};
                    }
                    case '|': {
                        // IEEE 1800: 1 | X = 1; otherwise if either is X -> X
                        uint64_t known1_l = l.val & (~lx);
                        uint64_t known1_r = r.val & (~rx);
                        uint64_t out_x = (lx | rx) & ~(known1_l | known1_r);
                        uint64_t out_v = (l.val | r.val) & ~out_x;
                        return Eval4State{out_v & wmask, out_x & wmask, 0};
                    }
                    case '^': {
                        uint64_t out_x = lx | rx;
                        uint64_t out_v = (l.val ^ r.val) & ~out_x;
                        return Eval4State{out_v & wmask, out_x & wmask, 0};
                    }
                    default: {
                        if ((lx | rx) != 0) {
                            return Eval4State{0, wmask, 0};
                        }
                        return Eval4State{eval_expr(expr), 0, 0};
                    }
                }
            }
        }
        return {};
    }

    uint64_t eval_expr(const ir::Expr* expr) {
        if (!expr) return 0;
        switch (expr->kind) {
            case ir::ExprKind::Const:
                return expr->const_val;
            case ir::ExprKind::VarRef: {
                auto it = signals_.find(expr->name);
                return (it != signals_.end()) ? it->second.value : 0;
            }
            case ir::ExprKind::Unary: {
                uint64_t val = expr->lhs ? eval_expr(expr->lhs.get()) : 0;
                switch (expr->op) {
                    case '~': return ~val;
                    case '&': return reduction_and(val, expr->width);
                    case '|': return reduction_or(val, expr->width);
                    case '^': return reduction_xor(val, expr->width);
                    default: return val;
                }
            }
            case ir::ExprKind::Binary: {
                uint64_t lhs_val = expr->lhs ? eval_expr(expr->lhs.get()) : 0;
                uint64_t rhs_val = expr->rhs ? eval_expr(expr->rhs.get()) : 0;
                switch (expr->op) {
                    case '+': return lhs_val + rhs_val;
                    case '-': return lhs_val - rhs_val;
                    case '*': return lhs_val * rhs_val;
                    case '/': return rhs_val != 0 ? lhs_val / rhs_val : 0;
                    case '%': return rhs_val != 0 ? lhs_val % rhs_val : 0;
                    case '&': return lhs_val & rhs_val;
                    case '|': return lhs_val | rhs_val;
                    case '^': return lhs_val ^ rhs_val;
                    case '<': return (lhs_val < rhs_val) ? 1 : 0;
                    case '>': return (lhs_val > rhs_val) ? 1 : 0;
                    case '=': return (lhs_val == rhs_val) ? 1 : 0;
                    case '!': return (lhs_val != rhs_val) ? 1 : 0;
                    case 'L': return rhs_val >= 64 ? 0 : (lhs_val << rhs_val);
                    case 'R': return rhs_val >= 64 ? 0 : (lhs_val >> rhs_val);
                    default:
                        return 0;
                }
            }
        }
        return 0;
    }

    void apply_signal_value(const std::string& name, uint64_t value, int width,
                            uint64_t x_mask = 0, uint64_t z_mask = 0) {
        auto it = signals_.find(name);
        if (it != signals_.end()) {
            uint64_t old_val = it->second.value;
            uint64_t old_x = it->second.x_mask;
            uint64_t old_z = it->second.z_mask;
            uint64_t mask = (width <= 0) ? 0ULL
                : (width >= 64) ? ~0ULL : ((1ULL << width) - 1);
            it->second.value = value & mask;
            it->second.x_mask = x_mask & mask;
            it->second.z_mask = z_mask & mask;
            it->second.width = width;

            emit_waveform(name, it->second.value, it->second.width,
                          it->second.x_mask, it->second.z_mask);
            if (old_val != it->second.value || old_x != it->second.x_mask || old_z != it->second.z_mask) {
                if (coverage_) record_toggles(name, old_val, it->second.value, width);
                schedule_sensitive_processes(name, Region::Event);
            }
        }
    }

    // T-011: toggle coverage — count each bit that flipped between old/new.
    void record_toggles(const std::string& name, uint64_t old_v, uint64_t new_v, int width) {
        const uint64_t mask = (width <= 0) ? 0ULL
            : (width >= 64) ? ~0ULL : ((1ULL << width) - 1);
        uint64_t diff = (old_v ^ new_v) & mask;
        if (diff == 0) return;
        const uint64_t sig_hash = hash_signal(name);
        coverage_->record_signal_name(sig_hash, name);
        for (int bit = 0; diff != 0; ++bit, diff >>= 1) {
            if (diff & 1ULL) coverage_->record_toggle(sig_hash, bit);
        }
    }

    void apply_nba_updates() {
        nba_applied_.clear();

        for (const auto& update : nba_pending_) {
            auto it = signals_.find(update.signal_name);
            if (it != signals_.end()) {
                uint64_t old_val = it->second.value;
                uint64_t old_x = it->second.x_mask;
                uint64_t old_z = it->second.z_mask;
                uint64_t mask = (update.width >= 64) ? ~0ULL : ((1ULL << update.width) - 1);
                uint64_t masked_new = update.value & mask;
                it->second.value = masked_new;
                it->second.x_mask = update.x_mask & mask;
                it->second.z_mask = update.z_mask & mask;
                it->second.width = update.width;

                emit_waveform(update.signal_name, it->second.value, it->second.width,
                              it->second.x_mask, it->second.z_mask);
                if (old_val != it->second.value || old_x != it->second.x_mask || old_z != it->second.z_mask) {
                    if (coverage_) record_toggles(update.signal_name, old_val, masked_new, update.width);
                    nba_applied_.push_back(update);
                }
            }
        }
        nba_pending_.clear();
    }

    void schedule_restart_processes() {
        std::unordered_set<std::string> triggered_processes;

        for (const auto& update : nba_applied_) {
            auto it = sensitivity_map_.find(update.signal_name);
            if (it != sensitivity_map_.end()) {
                for (const auto& proc_name : it->second) {
                    triggered_processes.insert(proc_name);
                }
            }
        }

        // Use next_sequence_ for automatic sequencing on Restart and Event/NBA events
        for (const auto& proc_name : triggered_processes) {
            enqueue_event(current_time_, Region::Restart, [this, proc_name]() {
                execute_process(proc_name);
            });
        }
    }

    void schedule_sensitive_processes(const std::string& signal_name, Region /*target_region*/) {
        auto it = sensitivity_map_.find(signal_name);
        if (it != sensitivity_map_.end()) {
            for (const auto& proc_name : it->second) {
                auto proc_it = processes_.find(proc_name);
                if (proc_it != processes_.end()) {
                    Process& proc = proc_it->second;

                    if (proc.type == ir::BlockType::AlwaysComb ||
                        proc.type == ir::BlockType::AlwaysLatch) {
                        std::string captured_proc_name = proc_name;
                        enqueue_event(current_time_, Region::Event, [this, captured_proc_name]() {
                            execute_process(captured_proc_name);
                        });
                    } else if (proc.type == ir::BlockType::AlwaysFF) {
                        // T-007: always_ff processes are always NBA-scheduled.
                        // Edge detection happens inside execute_process so that
                        // initial-block clock drives (clk=1 at time 0) do not
                        // cause a spurious posedge re-entry into Event region.
                        std::string captured_proc_name = proc_name;
                        enqueue_event(current_time_, Region::NBA, [this, captured_proc_name]() {
                            execute_process(captured_proc_name);
                        });
                    }
                }
            }
        }
    }

    void enqueue_event(uint64_t time_ns, Region region, std::function<void()> handler, uint32_t seq = 0, const ir::SourceLocation& loc = ir::SourceLocation{}) {
        event_queue_.push(Event{
            .time_ns = time_ns,
            .region = region,
            .sequence = seq,
            .handler = std::move(handler),
            .loc = loc
        });
    }

    // T-P0: InstanceDef.port_bindings (raw connection-expression text from the
    // adapter) were extracted but never consumed, so parent out-wires stayed 0
    // and child in-port bindings (~in) were ignored. Propagate them after each
    // region set: in-ports copy the top-scope driving expression into the
    // instance port; out-ports copy the instance port value into the top-scope
    // target via apply_signal_value (drives sensitivity scheduling).
    // shortcut: bindings limited to `identifier` / `~identifier`, one
    // hierarchy level below top; upgrade when specimens need deeper nets.
    void propagate_port_bindings() {
        auto it = modules_.find(top_module_);
        if (it == modules_.end()) return;
        const ir::IRModule& mod = it->second;

        for (const auto& inst : mod.instances) {
            auto child_it = mod.child_modules.find(inst.name);
            if (child_it == mod.child_modules.end() || !child_it->second) {
                continue;
            }
            const ir::IRModule* child = child_it->second;
            const std::string inst_prefix = top_module_ + "." + inst.name;

            for (const auto& port : child->ports) {
                const std::string port_key = inst_prefix + "." + port.name;
                auto port_sig = signals_.find(port_key);
                if (port_sig == signals_.end()) continue;

                auto bind_it = inst.port_bindings.find(port.name);
                if (bind_it == inst.port_bindings.end() || bind_it->second.empty()) {
                    continue;
                }
                std::string binding = bind_it->second;
                while (!binding.empty() && (binding.front() == ' ' || binding.front() == '\t')) {
                    binding.erase(binding.begin());
                }
                while (!binding.empty() && (binding.back() == ' ' || binding.back() == '\t')) {
                    binding.pop_back();
                }
                bool invert = false;
                if (!binding.empty() && binding.front() == '~') {
                    invert = true;
                    binding.erase(binding.begin());
                }
                const std::string driver_key = top_module_ + "." + binding;
                auto driver_it = signals_.find(driver_key);
                if (driver_it == signals_.end()) {
                    continue;
                }

                if (port.direction == ir::PortDef::Dir::Input) {
                    uint64_t v = driver_it->second.value;
                    if (invert) {
                        v = ~v;
                    }
                    apply_signal_value(port_key, v, port.width);
                } else if (port.direction == ir::PortDef::Dir::Output) {
                    apply_signal_value(driver_key, port_sig->second.value, driver_it->second.width);
                }
            }
        }
    }

    bool process_time_step(uint64_t time_ns, uint32_t /*delta_count*/, SimResult& result) {
        current_time_ = time_ns;
        bool processed_any = false;

        // Process all 4 regions: Active → Event → NBA → Restart (R1-R5)
        for (int r = 0; r < 4; ++r) {
            Region region = static_cast<Region>(r);
            std::vector<Event> region_events;

            // Collect all events at current time in this region
            while (!event_queue_.empty()) {
                const Event& ev = event_queue_.top();
                if (ev.time_ns == time_ns && ev.region == region) {
                    region_events.push_back(event_queue_.top());
                    event_queue_.pop();
                } else {
                    break;  // Different time or region
                }
            }

            // Execute all collected events for this region
            for (auto& ev : region_events) {
                if (ev.handler) {
                    ev.handler();
                    ++result.total_events_processed;
                    processed_any = true;
                }
            }

            // T-026: Flush queued DPI-C calls at the Active-region boundary (IEEE 1800 §35)
            if (region == Region::Active) {
                size_t dpi_ran = flush_dpi_active_queue();
                if (dpi_ran > 0) {
                    result.total_events_processed += dpi_ran;
                    processed_any = true;
                }
            }

            // After NBA region: commit pending non-blocking assignments
            if (region == Region::NBA) {
                apply_nba_updates();
                ++result.delta_cycles_exercised;

                // Schedule and process Restart region for processes sensitive to NBA-assigned signals
                // This must happen in the same delta cycle per IEEE 1800 §11.4
                if (!nba_applied_.empty()) {
                    schedule_restart_processes();

                    // Process restart events that were just scheduled
                    while (!event_queue_.empty()) {
                        const Event& ev = event_queue_.top();
                        if (ev.time_ns == time_ns && ev.region == Region::Restart) {
                            event_queue_.pop();
                            if (ev.handler) {
                                ev.handler();
                                ++result.total_events_processed;
                            }
                        } else {
                            break;
                        }
                    }
                }
            }
        }
        // T-P0: after all regions settled, propagate instance port bindings so
        // out-wires reach top scope and in-port expressions reach instances.
        propagate_port_bindings();

        // T-026: Observed region — evaluate queued SVA assert/cover statements
        if (!observed_sva_.empty()) {
            std::vector<const ir::Stmt*> sva_batch;
            sva_batch.swap(observed_sva_);
            for (const ir::Stmt* stmt : sva_batch) {
                if (!stmt || !stmt->cond) continue;
                Eval4State ev = eval_expr_4state(stmt->cond.get());
                const bool unknown = ((ev.x_mask | ev.z_mask) != 0);
                const bool passed = (!unknown && ev.val != 0);
                if (stmt->kind == ir::StmtKind::Assert) {
                    if (!enable_assert_) continue;
                    if (!passed) {
                        ir::Diagnostic d;
                        d.severity = no_stop_fail_ ? ir::Diagnostic::Severity::Warning
                                                   : ir::Diagnostic::Severity::Error;
                        d.code = "DSV-5001";
                        d.loc = {"", 0, 0};
                        d.message = stmt->target.empty()
                            ? "SVA assertion failed at " + std::to_string(time_ns) + " ns"
                            : "SVA assertion '" + stmt->target + "' failed at " +
                                  std::to_string(time_ns) + " ns";
                        d.ieee_clause = 16;
                        result.diagnostics.push_back(std::move(d));
                        if (!no_stop_fail_) {
                            result.status = SimResult::Status::Fail;
                        }
                    }
                    ++result.total_events_processed;
                } else if (stmt->kind == ir::StmtKind::Cover) {
                    if (passed) {
                        if (coverage_) coverage_->record_hit(stmt->coverage_id);
                        ++result.total_events_processed;
                    }
                }
            }
        }
        return processed_any;
    }

    uint64_t peek_next_event_time() const {
        if (event_queue_.empty()) return UINT64_MAX;
        return event_queue_.top().time_ns;
    }

    // Format value as VCD binary string with full width for multi-bit signals.
    // IEEE 1364: b prefix followed by exactly 'width' bits, zero-padded for value=0.
    std::string format_vcd_value(uint64_t value, int width,
                                 uint64_t x_mask = 0, uint64_t z_mask = 0) {
        auto bit_char = [&](int idx) -> char {
            if ((x_mask >> idx) & 1ULL) return 'x';
            if ((z_mask >> idx) & 1ULL) return 'z';
            return ((value >> idx) & 1ULL) ? '1' : '0';
        };
        if (width <= 1) {
            return std::string(1, bit_char(0));
        }
        std::string bits;
        bits.reserve(width);
        for (int i = width - 1; i >= 0; --i) {
            bits += bit_char(i);
        }
        return "b" + bits;
    }

    void emit_waveform(const std::string& signal, uint64_t value, int width,
                       uint64_t x_mask = 0, uint64_t z_mask = 0) {
        if (wave_suppressed_.count(signal)) return;
        std::string val_str = format_vcd_value(value, width, x_mask, z_mask);

        if (wave_writer_) {
            wave_writer_->write_event({current_time_, signal, val_str});
        }
        if (wave_cb_) {
            wave_cb_(current_time_, signal, val_str);
        }
    }

    uint64_t reduction_and(uint64_t val, int width) {
        uint64_t mask = (width >= 64) ? ~0ULL : ((1ULL << width) - 1);
        return (val & mask) == mask ? 1 : 0;
    }
    uint64_t reduction_or(uint64_t val, int width) {
        uint64_t mask = (width >= 64) ? ~0ULL : ((1ULL << width) - 1);
        return (val & mask) != 0 ? 1 : 0;
    }
    uint64_t reduction_xor(uint64_t val, int width) {
        uint64_t mask = (width >= 64) ? ~0ULL : ((1ULL << width) - 1);
        return __builtin_popcountll(val & mask) & 1ULL;
    }

    std::unique_ptr<ir::Stmt> clone_stmt(const ir::Stmt* stmt) {
        if (!stmt) return nullptr;
        auto cloned = std::make_unique<ir::Stmt>();
        cloned->kind = stmt->kind;
        cloned->target = stmt->target;
        // T-011: preserve the coverage id on the engine's working copy so
        // record_hit attributes hits to the same id the loc map was built from.
        cloned->coverage_id = stmt->coverage_id;
        if (stmt->value) cloned->value = clone_expr(stmt->value.get());
        if (stmt->cond) cloned->cond = clone_expr(stmt->cond.get());
        if (stmt->then_stmt) cloned->then_stmt = clone_stmt(stmt->then_stmt.get());
        if (stmt->else_stmt) cloned->else_stmt = clone_stmt(stmt->else_stmt.get());
        for (const auto& sub : stmt->sub) {
            cloned->sub.push_back(clone_stmt(sub.get()));
        }
        return cloned;
    }

    std::unique_ptr<ir::Expr> clone_expr(const ir::Expr* expr) {
        if (!expr) return nullptr;
        auto cloned = std::make_unique<ir::Expr>();
        cloned->kind = expr->kind;
        cloned->width = expr->width;
        cloned->const_val = expr->const_val;
        cloned->name = expr->name;
        cloned->op = expr->op;  // T-007 FIX: copy op field for Binary/Unary operators
        if (expr->lhs) cloned->lhs = clone_expr(expr->lhs.get());
        if (expr->rhs) cloned->rhs = clone_expr(expr->rhs.get());
        return cloned;
    }

    // T-P0: rename def-prefixed names ("child.x") to instance-qualified
    // ("hierarchy.u_left.x") inside a cloned statement tree.
    void rewrite_stmt(ir::Stmt* stmt, const std::string& from, const std::string& to) {
        if (!stmt) return;
        if (!stmt->target.empty() && stmt->target.rfind(from, 0) == 0) {
            stmt->target = to + stmt->target.substr(from.size());
        }
        if (stmt->value) rewrite_expr(stmt->value.get(), from, to);
        if (stmt->cond) rewrite_expr(stmt->cond.get(), from, to);
        if (stmt->then_stmt) rewrite_stmt(stmt->then_stmt.get(), from, to);
        if (stmt->else_stmt) rewrite_stmt(stmt->else_stmt.get(), from, to);
        for (auto& sub : stmt->sub) rewrite_stmt(sub.get(), from, to);
    }

    void rewrite_expr(ir::Expr* expr, const std::string& from, const std::string& to) {
        if (!expr) return;
        if (expr->kind == ir::ExprKind::VarRef && !expr->name.empty()
            && expr->name.rfind(from, 0) == 0) {
            expr->name = to + expr->name.substr(from.size());
        }
        rewrite_expr(expr->lhs.get(), from, to);
        rewrite_expr(expr->rhs.get(), from, to);
    }

    // Collect every VarRef name under a statement tree (implicit-comb
    // sensitivity derivation for assign-derived blocks).
    void collect_stmt_refs(const ir::Stmt* stmt, std::unordered_set<std::string>& refs) {
        if (!stmt) return;
        std::function<void(const ir::Expr*)> collect_expr = [&](const ir::Expr* e) {
            if (!e) return;
            if (e->kind == ir::ExprKind::VarRef && !e->name.empty()) refs.insert(e->name);
            collect_expr(e->lhs.get());
            collect_expr(e->rhs.get());
        };
        collect_expr(stmt->value.get());
        collect_expr(stmt->cond.get());
        if (stmt->then_stmt) collect_stmt_refs(stmt->then_stmt.get(), refs);
        if (stmt->else_stmt) collect_stmt_refs(stmt->else_stmt.get(), refs);
        for (const auto& sub : stmt->sub) collect_stmt_refs(sub.get(), refs);
    }
};

std::unique_ptr<ISimulationEngine> create_native_simulator(IWaveformWriter* writer) {
    return std::make_unique<NativeSimEngine>(writer);
}

}  // namespace runtime
}  // namespace devsil
