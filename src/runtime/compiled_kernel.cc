// T-024 — LLVM Compiled-Kernel Runtime Bridge implementation

#include "compiled_kernel.h"
#include "../core/diagnostics.h"

#ifdef DEV_SIL_BACKEND_REAL
#include "../compiler/llvm_machine_emitter.h"
#endif

#include <cstdlib>

#include <dlfcn.h>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <sys/wait.h>
#include <unistd.h>
#include <unordered_map>

namespace devsil {
namespace runtime {

namespace {

#ifdef DEV_SIL_BACKEND_REAL
std::string format_wave_val(uint64_t val, int width) {
    if (width <= 1) {
        return (val & 1ULL) ? "1" : "0";
    }
    std::string bits;
    bits.reserve(static_cast<size_t>(width));
    for (int i = width - 1; i >= 0; --i) {
        bits.push_back(((val >> i) & 1ULL) ? '1' : '0');
    }
    return "b" + bits;
}

std::string locate_cc_compiler() {
    const char* env_cc = std::getenv("CC");
    if (env_cc && *env_cc) return std::string(env_cc);
    return "cc";
}

bool link_shared_kernel(const std::string& cc,
                        const std::string& obj_path,
                        const std::string& storage_c,
                        const std::string& out_so) {
    pid_t pid = fork();
    if (pid < 0) return false;
    if (pid == 0) {
        char* const argv[] = {
            const_cast<char*>(cc.c_str()),
            const_cast<char*>("-shared"),
            const_cast<char*>("-fPIC"),
            const_cast<char*>("-O2"),
            const_cast<char*>(obj_path.c_str()),
            const_cast<char*>(storage_c.c_str()),
            const_cast<char*>("-o"),
            const_cast<char*>(out_so.c_str()),
            nullptr
        };
        execvp(cc.c_str(), argv);
        _exit(127);
    }
    int status = 0;
    waitpid(pid, &status, 0);
    return WIFEXITED(status) && WEXITSTATUS(status) == 0 &&
           std::filesystem::exists(out_so);
}
#endif

}  // namespace

CompiledKernel::~CompiledKernel() {
    if (handle_) {
        dlclose(handle_);
        handle_ = nullptr;
        tick_fn_ = nullptr;
    }
}

bool CompiledKernel::load(const std::string& so_path, const std::string& tick_symbol) {
    if (handle_) {
        dlclose(handle_);
        handle_ = nullptr;
        tick_fn_ = nullptr;
    }
    handle_ = dlopen(so_path.c_str(), RTLD_NOW);
    if (!handle_) return false;
    tick_fn_ = reinterpret_cast<void (*)()>(dlsym(handle_, tick_symbol.c_str()));
    if (!tick_fn_) {
        dlclose(handle_);
        handle_ = nullptr;
        return false;
    }
    so_path_ = so_path;
    return true;
}

void CompiledKernel::tick() {
    if (tick_fn_) tick_fn_();
}

void* CompiledKernel::signal_ptr(const std::string& name) const {
    if (!handle_) return nullptr;
    return dlsym(handle_, name.c_str());
}

class CompiledSimEngine final : public ISimulationEngine {
public:
    CompiledSimEngine(IWaveformWriter* writer, int opt_level)
        : wave_writer_(writer), opt_level_(opt_level) {}

    void initialize(ir::CompileUnit& unit, const std::string& top_module) override {
        unit_ = std::move(unit);
        if (!top_module.empty()) {
            unit_.top_module_name = top_module;
        }
        top_module_ = unit_.top_module_name;
    }

    void load_binary(const std::string& so_path) override {
        kernel_.load(so_path, top_module_);
    }

    void set_waveform_callback(WaveformCallback cb) override { wave_cb_ = std::move(cb); }
    void set_observer(SimObserver cb) override { observer_ = std::move(cb); }
    void stop() override { stopped_ = true; }

    SimResult run(const SimConfig& config) override {
        SimResult result;
        result.status = SimResult::Status::Pass;
        stopped_ = false;

        if (!top_module_.empty()) {
            unit_.top_module_name = top_module_;
        } else if (!config.top_module.empty()) {
            top_module_ = config.top_module;
            unit_.top_module_name = config.top_module;
        }

        auto mod_it = unit_.modules.find(top_module_);
        if (mod_it == unit_.modules.end()) {
            ir::DiagnosticSink sink{&result.diagnostics};
            sink.error("DSIM-9201", {}, "CompiledSimEngine: top module not found: " + top_module_);
            result.status = SimResult::Status::Error;
            return result;
        }

        struct SigMeta {
            std::string name;
            int width = 1;
        };
        std::vector<SigMeta> sigs;
        std::unordered_map<std::string, int> seen;
        for (const auto& p : mod_it->second.ports) {
            if (!seen.count(p.name)) {
                sigs.push_back({p.name, p.width > 0 ? p.width : 1});
                seen[p.name] = 1;
            }
        }
        for (const auto& s : mod_it->second.signals) {
            if (!seen.count(s.name)) {
                sigs.push_back({s.name, s.width > 0 ? s.width : 1});
                seen[s.name] = 1;
            }
        }

#ifndef DEV_SIL_BACKEND_REAL
        (void)opt_level_;
        (void)config;
        ir::DiagnosticSink sink{&result.diagnostics};
        sink.error("DSIM-9202", {},
                   "CompiledSimEngine requires LLVM real backend (DEV_SIL_BACKEND_REAL)");
        result.status = SimResult::Status::Error;
        return result;
#else
        namespace fs = std::filesystem;
        const fs::path work_dir =
            fs::temp_directory_path() /
            ("devsil_compiled_" + std::to_string(getpid()) + "_" + top_module_);
        fs::create_directories(work_dir);

        compiler::CompileRequest req;
        req.ir = std::move(unit_);
        req.options.opt_level = opt_level_;
        req.workdir = work_dir.string();

        auto emitter = compiler::create_llvm_machine_backend();
        auto resp = emitter->compile(req);
        if (resp.status != compiler::CompileResponse::Status::Success ||
            resp.object_file.empty()) {
            ir::DiagnosticSink sink{&result.diagnostics};
            sink.error("DSIM-9203", {},
                       "CompiledSimEngine: LLVM machine compilation failed");
            for (const auto& d : resp.diagnostics) {
                result.diagnostics.push_back(d);
            }
            fs::remove_all(work_dir);
            result.status = SimResult::Status::Error;
            return result;
        }

        const fs::path storage_c = work_dir / (top_module_ + "_storage.c");
        {
            std::ofstream out(storage_c);
            out << "#include <stdint.h>\n";
            for (const auto& s : sigs) {
                out << "uint64_t " << s.name << " = 0;\n";
            }
        }

        const fs::path kernel_so = work_dir / ("lib" + top_module_ + "_kernel.so");
        const std::string cc = locate_cc_compiler();
        if (!link_shared_kernel(cc, resp.object_file, storage_c.string(), kernel_so.string()) ||
            !kernel_.load(kernel_so.string(), top_module_)) {
            ir::DiagnosticSink sink{&result.diagnostics};
            sink.error("DSIM-9204", {},
                       "CompiledSimEngine: failed to link or dlopen compiled kernel");
            fs::remove_all(work_dir);
            result.status = SimResult::Status::Error;
            return result;
        }

        if (wave_writer_ && !config.source_file.empty()) {
            const std::string ext = wave_writer_->supports_fst() ? ".fst" : ".vcd";
            std::string wave_path = config.source_file;
            size_t dot = wave_path.rfind('.');
            if (dot != std::string::npos) wave_path.replace(dot, std::string::npos, ext);
            else wave_path += ext;
            result.vcd_path = wave_path;
            if (!wave_writer_->open(wave_path)) {
                ir::DiagnosticSink sink{&result.diagnostics};
                sink.error("DSIM-9205", {},
                           "CompiledSimEngine: failed to open waveform file: " + wave_path);
                fs::remove_all(work_dir);
                result.status = SimResult::Status::Error;
                return result;
            }

            std::vector<std::string> decls;
            decls.reserve(sigs.size());
            for (const auto& s : sigs) {
                decls.push_back(top_module_ + "." + s.name);
            }
            wave_writer_->write_header(decls);
        }

        std::unordered_map<std::string, uint64_t> prev_vals;
        uint64_t* clk_ptr = nullptr;
        if (!config.clock_port.empty()) {
            clk_ptr = static_cast<uint64_t*>(kernel_.signal_ptr(config.clock_port));
        }

        const uint64_t step_ns = 1;
        const uint64_t max_t = config.sim_duration_ns;
        for (uint64_t t = 0; t <= max_t && !stopped_; t += step_ns) {
            if (clk_ptr && t > 0) {
                *clk_ptr = (*clk_ptr ^ 1ULL) & 1ULL;
            }
            kernel_.tick();
            ++result.delta_cycles_exercised;

            for (const auto& s : sigs) {
                auto* ptr = static_cast<uint64_t*>(kernel_.signal_ptr(s.name));
                if (!ptr) continue;
                uint64_t mask = (s.width >= 64) ? ~0ULL : ((1ULL << s.width) - 1ULL);
                uint64_t val = (*ptr) & mask;
                auto pit = prev_vals.find(s.name);
                if (pit == prev_vals.end() || pit->second != val) {
                    prev_vals[s.name] = val;
                    ++result.total_events_processed;
                    const std::string hname = top_module_ + "." + s.name;
                    const std::string val_str = format_wave_val(val, s.width);
                    if (wave_writer_) {
                        wave_writer_->write_event({t, hname, val_str});
                    }
                    if (wave_cb_) {
                        wave_cb_(t, hname, val_str);
                    }
                }
            }

            if (observer_) {
                observer_(t, result.delta_cycles_exercised, false);
            }
            result.final_time_ns = t;
            if (!clk_ptr) break;
        }

        if (wave_writer_) {
            wave_writer_->close();
        }
        fs::remove_all(work_dir);
        return result;
#endif
    }

private:
    IWaveformWriter* wave_writer_ = nullptr;
    int opt_level_ = 2;
    ir::CompileUnit unit_;
    std::string top_module_;
    CompiledKernel kernel_;
    WaveformCallback wave_cb_;
    SimObserver observer_;
    bool stopped_ = false;
};

std::unique_ptr<ISimulationEngine> create_compiled_simulator(
    IWaveformWriter* writer, int opt_level) {
    return std::make_unique<CompiledSimEngine>(writer, opt_level);
}

}  // namespace runtime
}  // namespace devsil
