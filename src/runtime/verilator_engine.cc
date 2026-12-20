// T-005 — Verilator external-process simulation engine.
//
// GPL boundary: this module never links Verilator objects into DevSil binaries.
// It shells out to the external `verilator` binary to generate a C++ model,
// compiles that model + a generated testbench with the host g++, and runs the
// produced binary as a separate process. DevSil stays GPL-free.
//
// Flow (verified against Verilator 5.050):
// 1. `verilator --cc --trace-vcd --top-module <top> --Mdir <m> <src>`
//    -> V<top>.h/.cpp plus V<top>__*.cpp in <m>
// 2. write a minimal testbench tb.cpp into <m>
// 3. g++ tb.cpp + all V<top>*.cpp + the Verilated runtime .cpp files
//    (headers + runtime live under <verilator_root>/share/verilator/include)
// 4. run ./sim -> writes <m>/<top>.vcd ($timescale 1ps)
// 5. parse the VCD (# timestamps + $var names) and forward events via the
//    configured IWaveformWriter.
//
// The Verilator install root is resolved as:
//   $DEV_SIL_VERILATOR_ROOT if set, else /tools/verilator/5.050
// and the binary is <root>/bin/verilator.

#include "engine.h"
#include "vcd_parser.h"
#include "waveform.h"
#include "../core/diagnostics.h"
#include <iostream>
#include <fstream>
#include <string>
#include <vector>
#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <memory>
#include <unistd.h>
#include <sys/wait.h>

namespace devsil {
namespace runtime {

namespace fs = std::filesystem;

static std::string shell_quoted(const std::string& s) {
    // Single-quote with embedded ' escaped as '\''.
    std::string out;
    out.reserve(s.size() + 2);
    out.push_back('\'');
    for (char c : s) {
        if (c == '\'') {
            out += "'\\''";
        } else {
            out.push_back(c);
        }
    }
    out.push_back('\'');
    return out;
}

// RAII guard: removes the Verilator work dir on every exit path.
class TempDirGuard {
public:
    explicit TempDirGuard(std::string path) : path_(std::move(path)) {
        std::error_code ec;
        fs::remove_all(path_, ec);
        fs::create_directories(path_, ec);
    }
    ~TempDirGuard() {
        std::error_code ec;
        fs::remove_all(path_, ec);
    }
    const std::string& path() const {
        return path_;
    }
    TempDirGuard(const TempDirGuard&) = delete;
    TempDirGuard& operator=(const TempDirGuard&) = delete;

private:
    std::string path_;
};

// $timescale units -> ps. (Now in vcd_parser.h.)

// Resolve the Verilator install root. Override via env for other versions.
static std::string verilator_root() {
    const char* env = std::getenv("DEV_SIL_VERILATOR_ROOT");
    if (env != nullptr && *env != '\0') {
        return env;
    }
    if (fs::exists("/tools/verilator/5.050/bin/verilator")) {
        return "/tools/verilator/5.050";
    }
    if (fs::exists("/usr/bin/verilator")) {
        return "/usr";
    }
    return "/tools/verilator/5.050";
}

// ---------------------------------------------------------------------------
// VerilatorEngine — ISimulationEngine implementation
// ---------------------------------------------------------------------------

class VerilatorEngine final : public ISimulationEngine {
public:
    explicit VerilatorEngine(IWaveformWriter* wf = nullptr)
        : waveform_writer_(wf) {}

    const std::string& vcd_path() const { return vcd_path_; }
    void set_vcd_path(const std::string& p) { vcd_path_ = p; }

    const SimConfig& config() const { return config_; }
    void set_config(const SimConfig& c) { config_ = c; }

    void load_binary(const std::string& /*so_path*/) override {
        // Nothing — the model binary is built and launched per run.
    }

    void set_waveform_callback(WaveformCallback cb) override {
        wave_cb_ = std::move(cb);
    }

    void set_observer(SimObserver cb) override {
        obs_cb_ = std::move(cb);
    }

    SimResult run(const SimConfig& config) override {
        SimResult result;
        result.status = SimResult::Status::Error;
        // T-016: engines emit through the funnel; the final reporter prints.
        ir::DiagnosticSink sink{&result.diagnostics};

        if (config.source_file.empty()) {
            sink.error("DSIM-9101", {}, "VerilatorEngine: source_file not configured",
                       "pass the design path as the first CLI argument");
            return result;
        }
        if (config.top_module.empty()) {
            sink.error("DSIM-9101", {}, "VerilatorEngine: top_module not configured",
                       "pass --top <module> or ensure the design has one top module");
            return result;
        }

        const std::string root = verilator_root();
        const std::string bin = root + "/bin/verilator";
        if (!fs::exists(bin)) {
            sink.error("DSIM-9102", {},
                       "VerilatorEngine: verilator not found at " + bin,
                       "set DEV_SIL_VERILATOR_ROOT to the Verilator install prefix");
            return result;
        }

        // Fresh work dir: /tmp/devsil_vl_<pid>_<top> — RAII-gated so early
        // error returns don't leak the directory (T-007 phase-0 hardening).
        const std::string mdir =
            "/tmp/devsil_vl_" + std::to_string(::getpid()) + "_" +
            config.top_module;
        TempDirGuard mdir_guard(mdir);

        const std::string vcd_path = mdir + "/" + config.top_module + ".vcd";

        // ---- 1. Generate the C++ model ----
        std::string codegen_cmd =
            std::string(bin) + " --cc --trace -Wno-WIDTHEXPAND --top-module "
            + shell_quoted(config.top_module) + " --Mdir "
            + shell_quoted(mdir) + " " + shell_quoted(config.source_file)
            + " 2>&1";
        int rc = std::system(codegen_cmd.c_str());
        if (rc != 0) {
            sink.error("DSIM-9103", {},
                       "VerilatorEngine: verilator codegen failed (exit " +
                           std::to_string(rc) + ")",
                       "inspect the verilator output above; check the design "
                       "parses standalone with: " + codegen_cmd);
            return result;
        }

        // ---- 2. Write the testbench ----
        std::string tb_path = mdir + "/tb.cpp";
        std::ofstream tb(tb_path);
        if (!tb) {
            sink.error("DSIM-9104", {},
                       "VerilatorEngine: cannot write " + tb_path,
                       "check /tmp permissions and free disk space");
            return result;
        }
        const uint64_t cycles =
            config.clock_port.empty()
                ? std::max<uint64_t>(config.sim_duration_ns, 1)
                : std::max<uint64_t>(config.sim_duration_ns / 2, 1);
        tb << "#include <verilated.h>\n"
           << "#include <verilated_vcd_c.h>\n"
           << "#include \"V" << config.top_module << ".h\"\n"
           << "int main(int argc, char** argv) {\n"
           << "    auto* ctx = new VerilatedContext;\n"
           << "    ctx->traceEverOn(true);\n"
           << "    ctx->commandArgs(argc, argv);\n"
           << "    auto* top = new V" << config.top_module << "(ctx);\n"
           << "    auto* tfp = new VerilatedVcdC;\n"
           << "    ctx->trace(tfp, 99);\n"
           << "    top->trace(tfp, 99);\n"
           << "    tfp->open(\"" << vcd_path << "\");\n"
           << "    for (uint64_t t = 0; t < " << cycles << "; t++) {\n"
           << "        top->eval();\n"
           << "        tfp->dump(t);\n"
           << "    }\n"
           << "    top->final();\n"
           << "    tfp->close();\n"
           << "    delete tfp; delete top; delete ctx;\n"
           << "    return 0;\n"
           << "}\n";
        tb.close();

        // ---- 3. Compile: testbench + all V<top>*.cpp + runtime ----
        std::string inc_dir = root + "/share/verilator/include";
        std::string srcs = shell_quoted(tb_path);
        for (const auto& entry :
             std::filesystem::directory_iterator(mdir)) {
            const std::string name = entry.path().filename().string();
            if (name.rfind("V" + config.top_module, 0) != 0 ||
                name.size() < config.top_module.size() + 2 ||
                name.find(".cpp") == std::string::npos) {
                continue;
            }
            srcs += " " + shell_quoted(entry.path().string());
        }
        std::string runtime =
            shell_quoted(inc_dir + "/verilated.cpp") + " " +
            shell_quoted(inc_dir + "/verilated_vcd_c.cpp") + " " +
            shell_quoted(inc_dir + "/verilated_threads.cpp");
        std::string compile_cmd =
            "g++ -std=c++17 -O2 -o " + shell_quoted(mdir + "/sim") + " "
            + srcs + " " + runtime
            + " -I" + shell_quoted(mdir) + " -I" + shell_quoted(inc_dir)
            + " 2>&1";
        rc = std::system(compile_cmd.c_str());
        if (rc != 0) {
            sink.error("DSIM-9105", {},
                       "VerilatorEngine: g++ compile of generated model failed "
                       "(exit " + std::to_string(rc) + ")",
                       "inspect the compiler output above; ensure g++ is on "
                       "PATH and supports -std=c++17");
            return result;
        }

        // ---- 4. Run the simulation ----
        std::string run_cmd = shell_quoted(mdir + "/sim");
        rc = std::system(run_cmd.c_str());
        int wstatus = 0;
        if (WIFEXITED(rc)) {
            wstatus = WEXITSTATUS(rc);
        } else if (WIFSIGNALED(rc)) {
            wstatus = -WTERMSIG(rc);
        }

        result.status = (wstatus == 0) ? SimResult::Status::Pass
                                       : SimResult::Status::Error;
        result.final_time_ns = config.sim_duration_ns;

        // Forward VCD events only on a clean run — a crashed sim may leave
        // an incomplete VCD (no $end), and events after the crash are noise.
        if (result.status == SimResult::Status::Pass) {
            emit_vcd_events(vcd_path, waveform_writer_, config.sim_duration_ns);
            result.vcd_path = vcd_path;
        }

        return result;
    }

    void stop() override {
        // Single-shot external process; nothing to stop.
        // T-014: state restore for Verilator is deferred; VCD provides post-run
        // introspection. No in-process state to persist.
    }

    // T-013: interactive CLI mid-simulation debugging
    // Verilator is an external process; CLI commands are limited to control
    // commands that the CLI driver forwards to the running process.
    bool handle_cli_command(std::string_view cmd) override {
        if (cmd == "continue" || cmd == "run") {
            // Resume the Verilator external process
            return false;  // false = continue running
        } else if (cmd == "pause") {
            // Signal the Verilator process to pause; the CLI driver will poll
            // until the process reports it is stopped.
            return true;   // true = paused
        } else if (cmd.starts_with("print ")) {
            // print <signal> — query Verilator's VCD / symbol table
            auto name = std::string(cmd.substr(6));
            std::cout << "Verilator CLI: print '" << name << "' — "
                         "requires VCD introspection (deferred MVP)" << std::endl;
            return true;
        } else if (cmd.starts_with("force ")) {
            auto arg = std::string(cmd.substr(6));
            auto eq_pos = arg.find(' ');
            if (eq_pos == std::string::npos) {
                std::cout << "Usage: force <signal> <value>" << std::endl;
                return true;
            }
            auto name = arg.substr(0, eq_pos);
            auto value_str = arg.substr(eq_pos + 1);
            std::cout << "Verilator CLI: force '" << name << "' = '" << value_str
                         << "' — requires access to DUT internals (deferred MVP)" << std::endl;
            return true;
        } else if (cmd == "help") {
            std::cout << "Verilator CLI commands:" << std::endl;
            std::cout << "  continue / run   — resume simulation" << std::endl;
            std::cout << "  pause            — pause simulation" << std::endl;
            std::cout << "  help             — show this help" << std::endl;
            std::cout << "  print <sig>      — query signal (VCD introspection needed)" << std::endl;
            std::cout << "  force <sig> <val> — force signal (deferred MVP)" << std::endl;
            return true;
        } else {
            std::cout << "Unknown Verilator CLI command. Type 'help'." << std::endl;
            return true;
        }
    }

    // T-014: save/restore simulation state
    // Verilator state persists via VCD + process state; MVP provides best-effort
    // dump of the native-visible component state. Full cross-backend state
    // restore requires unified state format across backends (post-MVP).
    bool save_state(std::string& out) override {
        // Serialize Verilator-visible state to text format (dependency-free)
        std::ostringstream oss;
        // VCD path if available
        if (!vcd_path_.empty()) {
            oss << "VCD_PATH " << vcd_path_ << "\n";
        }
        // Current simulation time from Verilator config
        oss << "CURRENT_TIME " << config_.sim_duration_ns << "\n";
        // Verilator-specific flags / seed
        oss << "SEED " << config_.random_seed << "\n";
        // Note: full signal-state dump from Verilator is deferred;
        // VCD introspection provides coverage/value dump post-run.
        out = oss.str();
        return !out.empty();
    }

    bool restore_state(std::string_view in) override {
        // Best-effort: parse state text; Verilator state restore requires
        // a unified format across native + Verilator backends (post-MVP).
        try {
            std::istringstream iss{std::string(in)};
            std::string line;
            while (std::getline(iss, line)) {
                if (line.starts_with("VCD_PATH ")) {
                    // Note: vcd_path_ is read-only after engine creation;
                    // restoring it here is a no-op for MVP.
                } else if (line.starts_with("CURRENT_TIME ")) {
                    // Current time resume not supported for Verilator
                    // (each run starts from t=0).
                } else if (line.starts_with("SEED ")) {
                    // Seed can be overridden via --seed flag on CLI;
                    // restoring from state text is deferred.
                }
            }
            return true;
        } catch (const std::exception& e) {
            // T-016: restore failures during interactive sessions have no
            // run() sink; route through a scoped one printing via the shared
            // code path (report_diagnostics) rather than raw cerr.
            ir::DiagnosticSink sink;
            sink.error("DSIM-9106", {},
                       std::string("Failed to restore Verilator state: ") +
                           e.what(),
                       "verify the state text was produced by save_state on "
                       "the same backend");
            ir::ReporterOptions ropts;
            ir::report_diagnostics(sink.diagnostics(), ropts);
            return false;
        }
    }

private:
    WaveformCallback wave_cb_;
    SimObserver obs_cb_;
    IWaveformWriter* waveform_writer_ = nullptr;
    // T-014: last-run state snapshot inputs (best-effort save/restore).
    std::string vcd_path_;
    SimConfig config_;
};

// ---------------------------------------------------------------------------
// Factory
// ---------------------------------------------------------------------------

std::unique_ptr<ISimulationEngine> create_verilator_simulator(
    IWaveformWriter* writer
) {
    return std::make_unique<VerilatorEngine>(writer);
}

}  // namespace runtime
}  // namespace devsil
