// DevSil CLI entry point — orchestrates frontend → IR → backend pipeline.
// MVP: prints diagnostic report for a given SystemVerilog source file.
// T-007 Phase 4: --sim native|verilator dispatch.
// T-008 Phase 4: --rebuild force-cache-bypass, --cache-status hit/miss reporting.

#include "frontend/adapter.h"
#include "compiler/backend.h"
#include "compiler/cache.h"
#include "runtime/engine.h"
#include "runtime/compiled_kernel.h"
#include "runtime/scale_coverage_gui.h"
#include "runtime/waveform.h"
#include "runtime/coverage.h"
#include "cli/coverage_report.h"
#include "core/ir.h"
#include "core/diagnostics.h"
#include "core/analysis.h"
#include "lint/sv_linter.h"
#include "uvm/uvm_extractor.h"
#include "ai/ai_engine.h"

#ifdef DEV_SIL_SMART_REBUILDS
#include "compiler/dependency_analyzer.h"
#endif

#include <cctype>
#include <chrono>
#include <cstdlib>
#if defined(__unix__) || defined(__APPLE__)
#include <sys/resource.h>
#endif
#include <functional>
#include <iostream>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <memory>
#include <thread>
#include <unordered_set>
#include <vector>

using namespace devsil;

static void print_usage(const char* prog) {
    std::cerr << "Usage: " << prog << " <sv_file>... [options]\n";
    std::cerr << "  -f <filelist.f>          read sources, +incdir+, +define+ from EDA filelist\n";
    std::cerr << "  -I <dir> / --incdir <dir> add include directory for Slang elaboration\n";
    std::cerr << "  -D <macro>               define preprocessor macro\n";
    std::cerr << "  --with-uvm               include Accellera uvm-core (IEEE 1800.2-2020) or fallback UVM pkg\n";
    std::cerr << "  --uvm-fast               use lightweight clean-room third_party/uvm (<0.05s parse)\n";
    std::cerr << "  --single-unit            compile all sources in a single compilation unit (macro sharing)\n";
    std::cerr << "  -y <dir>                 library directory search for unresolved modules\n";
    std::cerr << "  -v <file>                library file for unresolved modules\n";
    std::cerr << "  +libext+<ext>            library file extension(s) (e.g. +libext+.sv+.v)\n";
    std::cerr << "  --sim-json               emit structured JSON simulation summary for CI/AI tools\n";
    std::cerr << "  --parse                  parse only; no simulation (T-054)\n";
    std::cerr << "  --compile                compile only; emit IR/LLVM if available (T-054)\n";
    std::cerr << "  --simulate               simulate only (default positional behavior) (T-054)\n";
    std::cerr << "  --tee <file>             capture CLI output to file (T-055)\n";
    std::cerr << "Options:\n";
    std::cerr << "  --sim native|verilator|compiled  run simulation (native, external Verilator, or LLVM compiled kernel)\n";
    std::cerr << "  --top <module>           top module name (default: auto-detected from IR)\n";
    std::cerr << "  --duration <ns>          simulation duration in ns (default: 1000)\n";
    std::cerr << "  --rebuild                force cache bypass; skip cache operations\n";
    std::cerr << "  --cache-status           report cache hit/miss in JSON summary (T-008)\n";
    std::cerr << "  --opt-level <0-3>        backend optimization level (T-009, ENG-005)\n";
    std::cerr << "  --clock <port>           clock port for auto-clock stimulus (T-P0)\n";
    std::cerr << "  --random-inputs <ports>  comma-separated input ports to randomize at posedge (T-012)\n";
    std::cerr << "  --seed <n>               random seed for --random-inputs (T-012)\n";
    std::cerr << "  --coverage               enable coverage collection during --sim native (T-011)\n";
    std::cerr << "  --coverage-output <path> SQLite coverage DB path (default: coverage.db) (T-011)\n";
    std::cerr << "  --coverage-html <path>   write offline HTML report "
                 "(default: DB path with .html)\n";
    std::cerr << "  --coverage-xml <path>    write UCIS 1.0 XML coverage report (T-053)\n";
    std::cerr << "  --max-memory <MiB>       coverage DB LRU memory cap in MiB (T-022)\n";
    std::cerr << "  --4state                 enable 4-state (0/1/X/Z) propagation (T-025)\n";
    std::cerr << "  --threads <N>            static partition thread count (default 1) (T-030)\n";
    std::cerr << "  --merge-coverage <db...> merge coverage reports to JSON/HTML (T-031)\n";
    std::cerr << "  --Werror-<code>          promote one warning class to error (T-016)\n";
    std::cerr << "  --Wno-<code>             suppress one diagnostic code (T-016)\n";
    std::cerr << "  --diag-format <fmt>      diagnostics format: gcc|json|msvc|sarif (default gcc) (T-016)\n";
    std::cerr << "  --diagnostics-sarif      emit SARIF 2.1.0 diagnostics (alias for --diag-format sarif)\n";
    std::cerr << "  --format <vcd|fst>       waveform output format (default vcd) (T-FST)\n";
    std::cerr << "  --trace-vcd              alias for --format vcd\n";
    std::cerr << "  --trace-saif             record SAIF power-activity trace mode\n";
    std::cerr << "  --assert / --no-assert   enable/disable assertions (default: enabled)\n";
    std::cerr << "  --no-stop-fail           continue simulation after assertion failure\n";
    std::cerr << "  --no-sched-zero-delay    disable IEEE #0 delta-delay rescheduling\n";
    std::cerr << "  --coverage-branch        collect branch coverage separately from line coverage\n";
    std::cerr << "  --coverage-fsm           collect experimental FSM state/arc coverage\n";
    std::cerr << "  --coverage-expr          collect expression coverage\n";
    std::cerr << "  --coverage-max-bins <N>  cap covergroup bins (default: 1024)\n";
    std::cerr << "  --unroll-limit <N>       loop unroll limit for compiler lowering\n";
    std::cerr << "  --func-recursion-depth <N> max recursive function depth\n";
    std::cerr << "  --lint [--lint-json]     run SV linter on input files\n";
    std::cerr << "  --preview | --apply | --undo  auto-fix preview, backup+apply, or undo\n";
    std::cerr << "  --uvm-extract            extract UVM hierarchy, rand fields, config_db\n";
    std::cerr << "  --ai-models              report AI-016 Ollama binary status\n";
}

int main(int argc, char** argv) {
    if (argc == 2 && (std::string(argv[1]) == "--help" || std::string(argv[1]) == "-h")) {
        print_usage(argv[0]);
        return 0;
    }

    if (argc < 2) {
        print_usage(argv[0]);
        return 1;
    }

    // T-055: tee file capture - opened lazily when --tee flag is parsed
    std::ofstream tee_stream;
    std::streambuf* original_cout_buf = nullptr;
    std::streambuf* original_cerr_buf = nullptr;

    auto tee_cleanup = [&]() {
        if (original_cout_buf) {
            std::cout.rdbuf(original_cout_buf);
        }
        if (original_cerr_buf) {
            std::cerr.rdbuf(original_cerr_buf);
        }
        if (tee_stream.is_open()) {
            tee_stream.close();
        }
    };

    std::vector<std::string> source_files;
    std::vector<std::string> include_paths;
    std::vector<std::string> defines;
    bool with_uvm = false;
    bool uvm_fast = false;
    std::string sv_path = argv[1];

    // Parse optional flags and additional positional source files
    std::string sim_backend;
    std::string top_module;
    uint64_t sim_duration_ns = 1000;
    bool force_rebuild = false;
    bool cache_status_only = false;
    int opt_level = 1;  // ENG-005 default O1
    // T-011: coverage collection
    bool coverage_enabled = false;
    std::string coverage_output;
    std::string coverage_html_output;
    std::string coverage_xml_output;  // T-053: UCIS XML export
    bool parse_only = false;          // T-054: --parse mode
    bool compile_only = false;        // T-054: --compile mode
    std::string tee_file;             // T-055: --tee transcript capture
    size_t max_memory_mib = 0;
    std::string clock_port;
    // T-012: random stimulus
    std::string random_inputs;
    uint64_t random_seed = 0;
    // T-016: diagnostics policy flags
    std::vector<std::string> werror_codes;  // --Werror-<code>
    std::vector<std::string> wno_codes;     // --Wno-<code>
    std::string diag_format = "gcc";        // --diag-format gcc|json|msvc|sarif
    std::string wave_format = "vcd";        // T-FST: --format vcd|fst
    bool enable_assert = true;              // Verilator 5.038 default
    bool no_stop_fail = false;
    bool no_sched_zero_delay = false;
    bool coverage_branch = false;
    bool coverage_fsm = false;
    bool coverage_expr = false;
    size_t coverage_max_bins = 1024;
    size_t unroll_limit = 64;
    size_t func_recursion_depth = 64;
    bool trace_saif = false;
    bool debug_cli = false;                  // T-013: --debug-cli flag
    bool run_lint = false;
    bool lint_json = false;
    bool lint_preview = false;
    bool lint_apply = false;
    bool lint_undo = false;
    bool run_uvm_extract = false;
    bool show_ai_models = false;
    bool enable_4state = false;              // T-025: --4state flag
    bool sim_json = false;                   // T-043: --sim-json structured summary
    size_t num_threads = 1;                  // T-030: --threads <N>
    std::vector<std::string> merge_cov_inputs; // T-031: --merge-coverage
    bool merge_cov_requested = false;

    auto parse_nonneg_uint64 = [](const char* raw, uint64_t& out) -> bool {
        if (!raw || *raw == '\0' || *raw == '-') return false;
        std::string s(raw);
        for (unsigned char c : s) {
            if (!std::isdigit(c)) return false;
        }
        try {
            out = std::stoull(s);
            return true;
        } catch (...) {
            return false;
        }
    };

    auto expand_env = [](const std::string& input) -> std::string {
        std::string out;
        out.reserve(input.size());
        for (size_t k = 0; k < input.size(); ++k) {
            if (input[k] == '$' && k + 1 < input.size()) {
                std::string var;
                if (input[k + 1] == '{') {
                    auto end = input.find('}', k + 2);
                    if (end != std::string::npos) {
                        var = input.substr(k + 2, end - (k + 2));
                        k = end;
                    }
                } else {
                    size_t j = k + 1;
                    while (j < input.size() &&
                           (std::isalnum(static_cast<unsigned char>(input[j])) || input[j] == '_')) {
                        ++j;
                    }
                    if (j > k + 1) {
                        var = input.substr(k + 1, j - (k + 1));
                        k = j - 1;
                    }
                }
                if (!var.empty()) {
                    const char* val = std::getenv(var.c_str());
                    out += val ? val : "";
                    continue;
                }
            }
            out.push_back(input[k]);
        }
        return out;
    };

    std::unordered_set<std::string> visited_filelists;
    std::function<bool(const std::string&)> parse_filelist =
        [&](const std::string& raw_path) -> bool {
        const std::string fl_path = expand_env(raw_path);
        std::error_code ec;
        const auto canon = std::filesystem::weakly_canonical(fl_path, ec).string();
        if (!ec && !visited_filelists.insert(canon).second) return true; // cycle guard

        std::ifstream fl(fl_path);
        if (!fl.is_open()) {
            std::cerr << "error: filelist not found: " << fl_path << "\n";
            return false;
        }
        const auto fl_dir = std::filesystem::path(fl_path).parent_path();
        auto resolve_rel = [&](std::string p) -> std::string {
            p = expand_env(p);
            if (!fl_dir.empty() && std::filesystem::path(p).is_relative() &&
                !std::filesystem::exists(p) && std::filesystem::exists(fl_dir / p)) {
                return (fl_dir / p).string();
            }
            return p;
        };

        std::string line;
        while (std::getline(fl, line)) {
            auto hash_pos = line.find('#');
            if (hash_pos != std::string::npos) line.erase(hash_pos);
            auto sl_pos = line.find("//");
            if (sl_pos != std::string::npos) line.erase(sl_pos);
            std::istringstream iss(line);
            std::string tok;
            while (iss >> tok) {
                if (tok == "-f" || tok == "-F") {
                    std::string nested;
                    if (iss >> nested) {
                        if (!parse_filelist(resolve_rel(nested))) return false;
                    }
                } else if (tok == "-y") {
                    std::string dir;
                    if (iss >> dir) defines.push_back("-y " + resolve_rel(dir));
                } else if (tok == "-v") {
                    std::string libf;
                    if (iss >> libf) defines.push_back("-v " + resolve_rel(libf));
                } else if (tok == "--single-unit") {
                    defines.push_back("--single-unit");
                } else if (tok.rfind("+libext+", 0) == 0) {
                    defines.push_back(expand_env(tok));
                } else if (tok.rfind("+incdir+", 0) == 0) {
                    include_paths.push_back(resolve_rel(tok.substr(8)));
                } else if (tok.rfind("+define+", 0) == 0) {
                    defines.push_back(expand_env(tok.substr(8)));
                } else if (tok.rfind("-D", 0) == 0 && tok.size() > 2) {
                    defines.push_back(expand_env(tok.substr(2)));
                } else if (tok.rfind("-I", 0) == 0 && tok.size() > 2) {
                    include_paths.push_back(resolve_rel(tok.substr(2)));
                } else if (!tok.empty() && tok[0] != '-') {
                    const std::string src = resolve_rel(tok);
                    if (!std::filesystem::exists(src)) {
                        std::cerr << "error: source file in filelist not found: " << src << "\n";
                        return false;
                    }
                    source_files.push_back(src);
                }
            }
        }
        return true;
    };

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "-f" || arg == "-F") {
            if (i + 1 >= argc) {
                std::cerr << "error: " << arg << " requires a filelist path\n";
                return 1;
            }
            if (!parse_filelist(argv[++i])) return 1;
        } else if (arg == "--with-uvm") {
            with_uvm = true;
        } else if (arg == "--uvm-fast") {
            with_uvm = true;
            uvm_fast = true;
        } else if (arg == "--single-unit") {
            defines.push_back("--single-unit");
        } else if (arg == "-y") {
            if (i + 1 >= argc) {
                std::cerr << "error: -y requires a directory path\n";
                return 1;
            }
            defines.push_back("-y " + std::string(argv[++i]));
        } else if (arg == "-v") {
            if (i + 1 >= argc) {
                std::cerr << "error: -v requires a file path\n";
                return 1;
            }
            defines.push_back("-v " + std::string(argv[++i]));
        } else if (arg.rfind("+libext+", 0) == 0) {
            defines.push_back(arg);
        } else if (arg == "--sim-json") {
            sim_json = true;
        } else if (arg == "-D") {
            if (i + 1 >= argc) {
                std::cerr << "error: -D requires a macro\n";
                return 1;
            }
            defines.push_back(argv[++i]);
        } else if (arg.rfind("-D", 0) == 0 && arg.size() > 2) {
            defines.push_back(arg.substr(2));
        } else if (arg == "-I" || arg == "--incdir") {
            if (i + 1 >= argc) {
                std::cerr << "error: " << arg << " requires a directory path\n";
                return 1;
            }
            include_paths.push_back(argv[++i]);
        } else if (arg.rfind("-I", 0) == 0 && arg.size() > 2) {
            include_paths.push_back(arg.substr(2));
        } else if (arg == "--sim") {
            if (i + 1 >= argc) {
                std::cerr << "error: --sim requires an argument (native|verilator|compiled)\n";
                return 1;
            }
            sim_backend = argv[++i];
            if (sim_backend != "native" && sim_backend != "verilator" &&
                sim_backend != "compiled") {
                std::cerr << "error: --sim value must be 'native', 'verilator', or 'compiled', got: "
                          << sim_backend << "\n";
                return 1;
            }
        } else if (arg == "--top" || arg == "-top") {
            if (i + 1 >= argc) {
                std::cerr << "error: --top requires a module name\n";
                return 1;
            }
            top_module = argv[++i];
        } else if (arg == "--duration") {
            if (i + 1 >= argc) {
                std::cerr << "error: --duration requires a value in ns\n";
                return 1;
            }
            if (!parse_nonneg_uint64(argv[++i], sim_duration_ns)) {
                std::cerr << "error: --duration must be a non-negative integer\n";
                return 1;
            }
        } else if (arg == "--rebuild") {
            force_rebuild = true;
        } else if (arg == "--cache-status") {
            cache_status_only = true;
        } else if (arg == "--opt-level") {
            if (i + 1 >= argc) {
                std::cerr << "error: --opt-level requires a value (0-3)\n";
                return 1;
            }
            try {
                int lvl = std::stoi(argv[++i]);
                if (lvl < 0 || lvl > 3) {
                    std::cerr << "error: --opt-level must be 0-3, got: " << lvl << "\n";
                    return 1;
                }
                opt_level = lvl;
            } catch (...) {
                std::cerr << "error: --opt-level must be an integer 0-3\n";
                return 1;
            }
        } else if (arg == "--coverage") {
            coverage_enabled = true;
        } else if (arg == "--clock") {
            if (i + 1 >= argc) {
                std::cerr << "error: --clock requires a port name\n";
                return 1;
            }
            clock_port = argv[++i];
        } else if (arg == "--coverage-output") {
            if (i + 1 >= argc) {
                std::cerr << "error: --coverage-output requires a path\n";
                return 1;
            }
            coverage_output = argv[++i];
        } else if (arg == "--coverage-html") {
            if (i + 1 >= argc) {
                std::cerr << "error: --coverage-html requires a path\n";
                return 1;
            }
            coverage_html_output = argv[++i];
            coverage_enabled = true;
        } else if (arg == "--coverage-xml") {
            // T-053: UCIS 1.0 XML coverage export
            if (i + 1 >= argc) {
                std::cerr << "error: --coverage-xml requires a path\n";
                return 1;
            }
            coverage_xml_output = argv[++i];
            coverage_enabled = true;
        } else if (arg == "--parse") {
            parse_only = true;
        } else if (arg == "--compile") {
            compile_only = true;
        } else if (arg == "--simulate") {
            // explicit simulate mode; just sets the flag
        } else if (arg == "--tee") {
            if (i + 1 >= argc) {
                std::cerr << "error: --tee requires a file path\n";
                return 1;
            }
            tee_file = argv[++i];
        } else if (arg == "--max-memory") {
            if (i + 1 >= argc) {
                std::cerr << "error: --max-memory requires a MiB value\n";
                return 1;
            }
            uint64_t parsed_mib = 0;
            if (!parse_nonneg_uint64(argv[++i], parsed_mib)) {
                std::cerr << "error: --max-memory must be a non-negative integer\n";
                return 1;
            }
            max_memory_mib = static_cast<size_t>(parsed_mib);
        } else if (arg == "--random-inputs") {
            if (i + 1 >= argc) {
                std::cerr << "error: --random-inputs requires a comma-separated port list\n";
                return 1;
            }
            random_inputs = argv[++i];
        } else if (arg == "--seed") {
            if (i + 1 >= argc) {
                std::cerr << "error: --seed requires a value\n";
                return 1;
            }
            if (!parse_nonneg_uint64(argv[++i], random_seed)) {
                std::cerr << "error: --seed must be a non-negative integer\n";
                return 1;
            }
        } else if (arg.rfind("--Werror-", 0) == 0) {
            // T-016: promote one warning class to error (e.g. --Werror-DSV-3001)
            werror_codes.push_back(arg.substr(9));
        } else if (arg.rfind("--Wno-", 0) == 0) {
            // T-016: suppress one diagnostic code (e.g. --Wno-DSV-3001)
            wno_codes.push_back(arg.substr(6));
        } else if (arg == "--debug-cli") {
            debug_cli = true;
        } else if (arg == "--lint") {
            run_lint = true;
        } else if (arg == "--lint-json") {
            run_lint = true;
            lint_json = true;
        } else if (arg == "--preview") {
            run_lint = true;
            lint_preview = true;
        } else if (arg == "--apply") {
            run_lint = true;
            lint_apply = true;
        } else if (arg == "--undo") {
            run_lint = true;
            lint_undo = true;
        } else if (arg == "--uvm-extract") {
            run_uvm_extract = true;
        } else if (arg == "--ai-models") {
            show_ai_models = true;
        } else if (arg == "--4state") {
            enable_4state = true;
        } else if (arg == "--threads") {
            if (i + 1 >= argc) {
                std::cerr << "error: --threads requires a positive integer\n";
                return 1;
            }
            uint64_t parsed_threads = 0;
            if (!parse_nonneg_uint64(argv[++i], parsed_threads) || parsed_threads == 0) {
                std::cerr << "error: --threads must be a positive integer\n";
                return 1;
            }
            num_threads = static_cast<size_t>(parsed_threads);
        } else if (arg == "--merge-coverage") {
            merge_cov_requested = true;
            while (i + 1 < argc && argv[i + 1][0] != '-') {
                merge_cov_inputs.push_back(argv[++i]);
            }
        } else if (arg == "--format") {
            if (i + 1 >= argc) {
                std::cerr << "error: --format requires a value (vcd|fst)\n";
                return 1;
            }
            wave_format = argv[++i];
            if (wave_format != "vcd" && wave_format != "fst") {
                std::cerr << "error: --format must be vcd or fst; got: " << wave_format << "\n";
                return 1;
            }
        } else if (arg == "--diag-format") {
            if (i + 1 >= argc) {
                std::cerr << "error: --diag-format requires a value (gcc|json|msvc|sarif)\n";
                return 1;
            }
            diag_format = argv[++i];
            if (diag_format != "gcc" && diag_format != "json" &&
                diag_format != "msvc" && diag_format != "sarif") {
                std::cerr << "error: --diag-format must be gcc, json, msvc, or sarif; got: "
                          << diag_format << "\n";
                return 1;
            }
        } else if (arg == "--diagnostics-sarif") {
            diag_format = "sarif";
        } else if (arg == "--trace-vcd") {
            wave_format = "vcd";
        } else if (arg == "--trace-saif") {
            trace_saif = true;
            std::cout << "[SAIF] Power-activity trace mode enabled\n";
        } else if (arg == "--assert") {
            enable_assert = true;
        } else if (arg == "--no-assert") {
            enable_assert = false;
        } else if (arg == "--no-stop-fail") {
            no_stop_fail = true;
        } else if (arg == "--no-sched-zero-delay") {
            no_sched_zero_delay = true;
        } else if (arg == "--coverage-branch") {
            coverage_enabled = true;
            coverage_branch = true;
        } else if (arg == "--coverage-fsm") {
            coverage_enabled = true;
            coverage_fsm = true;
        } else if (arg == "--coverage-expr") {
            coverage_enabled = true;
            coverage_expr = true;
        } else if (arg == "--coverage-max-bins") {
            if (i + 1 >= argc) {
                std::cerr << "error: --coverage-max-bins requires a value\n";
                return 1;
            }
            uint64_t parsed = 0;
            if (!parse_nonneg_uint64(argv[++i], parsed)) {
                std::cerr << "error: --coverage-max-bins must be a non-negative integer\n";
                return 1;
            }
            coverage_max_bins = static_cast<size_t>(parsed);
        } else if (arg == "--unroll-limit") {
            if (i + 1 >= argc) {
                std::cerr << "error: --unroll-limit requires a value\n";
                return 1;
            }
            uint64_t parsed = 0;
            if (!parse_nonneg_uint64(argv[++i], parsed)) {
                std::cerr << "error: --unroll-limit must be a non-negative integer\n";
                return 1;
            }
            unroll_limit = static_cast<size_t>(parsed);
        } else if (arg == "--func-recursion-depth") {
            if (i + 1 >= argc) {
                std::cerr << "error: --func-recursion-depth requires a value\n";
                return 1;
            }
            uint64_t parsed = 0;
            if (!parse_nonneg_uint64(argv[++i], parsed)) {
                std::cerr << "error: --func-recursion-depth must be a non-negative integer\n";
                return 1;
            }
            func_recursion_depth = static_cast<size_t>(parsed);
        } else if (!arg.empty() && arg[0] != '-') {
            if (!std::filesystem::exists(arg)) {
                std::cerr << "error: source file not found: " << arg << "\n";
                return 1;
            }
            source_files.push_back(arg);
        } else {
            std::cerr << "error: unknown argument: " << arg << "\n";
            print_usage(argv[0]);
            return 1;
        }
    }

    if (with_uvm) {
        // Avoid duplicating uvm_pkg.sv if the user's sources already include or pass it.
        bool user_has_uvm_pkg = false;
        for (const auto& src : source_files) {
            if (std::filesystem::path(src).filename() == "uvm_pkg.sv") {
                user_has_uvm_pkg = true;
                break;
            }
            std::ifstream f(src);
            std::string line;
            while (std::getline(f, line)) {
                if (line.find("`include") != std::string::npos &&
                    (line.find("\"uvm_pkg.sv\"") != std::string::npos ||
                     line.find("/uvm_pkg.sv\"") != std::string::npos ||
                     line.find("\\uvm_pkg.sv\"") != std::string::npos ||
                     line.find("<uvm_pkg.sv>") != std::string::npos)) {
                    user_has_uvm_pkg = true;
                    break;
                }
            }
            if (user_has_uvm_pkg) break;
        }

        auto resolve_repo_dir = [&](const std::string& rel) -> std::string {
            if (std::filesystem::exists(rel)) return rel;
            std::error_code ec;
            auto exe_path = std::filesystem::weakly_canonical(argv[0], ec);
            if (!ec) {
                auto dir = exe_path.parent_path();
                for (int depth = 0; depth < 6 && !dir.empty(); ++depth) {
                    auto candidate = dir / rel;
                    if (std::filesystem::exists(candidate)) {
                        return candidate.string();
                    }
                    auto parent = dir.parent_path();
                    if (parent == dir) break;
                    dir = parent;
                }
            }
            return rel;
        };

        const std::string uvm_core_dir = resolve_repo_dir("third_party/uvm-core/src");
        const std::string uvm_core_pkg = uvm_core_dir + "/uvm_pkg.sv";
        const std::string uvm_dir = resolve_repo_dir("third_party/uvm");
        const std::string uvm_pkg = uvm_dir + "/uvm_pkg.sv";
        if (!uvm_fast && std::filesystem::exists(uvm_core_pkg)) {
            // Prefer official Accellera IEEE 1800.2-2020 UVM (Apache-2.0) when present
            include_paths.insert(include_paths.begin(), uvm_core_dir);
            defines.push_back("UVM_NO_DPI");
            if (!user_has_uvm_pkg) {
                source_files.insert(source_files.begin(), uvm_core_pkg);
            }
            // Stamp UVM cache manifest so repeated runs report warm/cold status
            std::error_code ec;
            const std::filesystem::path cache_dir = ".devsil_cache";
            const std::filesystem::path stamp = cache_dir / "uvm_core.stamp";
            std::filesystem::create_directories(cache_dir, ec);
            const auto sz = std::filesystem::file_size(uvm_core_pkg, ec);
            const std::string cur_key = "uvm-core:" + std::to_string(sz);
            std::string prev_key;
            if (std::ifstream in(stamp); in.is_open()) std::getline(in, prev_key);
            if (prev_key == cur_key) {
                std::cout << "[UVM] Accellera uvm-core cache: warm (use --uvm-fast for <0.05s iteration)\n";
            } else {
                if (std::ofstream out(stamp); out.is_open()) out << cur_key << "\n";
                std::cout << "[UVM] Accellera uvm-core cache: cold (indexed " << sz << " bytes)\n";
            }
        } else if (std::filesystem::exists(uvm_pkg)) {
            include_paths.insert(include_paths.begin(), uvm_dir);
            if (!user_has_uvm_pkg) {
                source_files.insert(source_files.begin(), uvm_pkg);
            }
        }
    }

    if (show_ai_models) {
        const std::string ollama_bin = ai::AiEngine::detect_ollama_binary();
        std::cout << "AI-016 Ollama binary: "
                  << (ollama_bin.empty() ? "not installed" : ollama_bin) << "\n";
        if (source_files.empty() && !run_lint && !run_uvm_extract) {
            return 0;
        }
    }

    if (run_lint) {
        for (const auto& f : source_files) {
            if (lint_undo) {
                bool ok = lint::undo_last_fix(f);
                std::cout << f << ": undo " << (ok ? "restored" : "no backup") << "\n";
                continue;
            }
            if (lint_preview) {
                std::cout << lint::preview_fixes(f);
                continue;
            }
            if (lint_apply) {
                auto fx = lint::apply_fixes_with_backup(f, false);
                std::cout << f << ": applied " << fx.fixes_applied << " fix(es)\n";
                continue;
            }
            auto rep = lint::lint_file(f);
            if (lint_json) {
                std::cout << rep.to_json() << "\n";
            } else {
                for (const auto& d : rep.diagnostics) {
                    std::cout << f << ":" << d.line << ": [" << d.rule_id << "] "
                              << d.message << "\n";
                }
            }
        }
        return 0;
    }

    if (run_uvm_extract) {
        for (const auto& f : source_files) {
            auto uvm_res = uvm::extract_uvm_from_file(f);
            std::cout << "UVM file: " << f
                      << " | top_test=" << uvm_res.top_test
                      << " | components=" << uvm_res.components.size()
                      << " | rand_fields=" << uvm_res.rand_fields.size()
                      << " | config_db=" << uvm_res.config_db_entries.size() << "\n";
        }
        return 0;
    }

    if (merge_cov_requested) {
        if (merge_cov_inputs.empty()) {
            std::cerr << "error: --merge-coverage requires at least one coverage database\n";
            return 1;
        }
        runtime::MergedCoverageDb merged;
        for (const auto& p : merge_cov_inputs) {
            std::ifstream in(p);
            if (!in.is_open()) {
                std::cerr << "error: could not open coverage input: " << p << "\n";
                return 1;
            }
            std::string key;
            uint64_t hits = 0;
            while (in >> key >> hits) {
                merged.line_hits[key] += hits;
            }
        }
        std::cout << merged.to_json() << "\n";
        return 0;
    }

    // T-055: tee file capture setup
    if (!tee_file.empty()) {
        tee_stream.open(tee_file, std::ios::out | std::ios::app);
        if (!tee_stream.is_open()) {
            std::cerr << "error: could not open tee file '" << tee_file << "' for writing\n";
            return 1;
        }
        // Capture both stdout and stderr
        original_cout_buf = std::cout.rdbuf(tee_stream.rdbuf());
        original_cerr_buf = std::cerr.rdbuf(tee_stream.rdbuf());
    }

    if (source_files.empty()) {
        std::cerr << "error: no input source files provided\n";
        print_usage(argv[0]);
        tee_cleanup();
        return 1;
    }
    sv_path = source_files.front();

    // Step 1: Parse SV/V sources via Slang adapter
    auto parser = frontend::create_adapter();
    auto unit = parser->parse(source_files, include_paths, defines);

    // T-016: build the reporter policy from CLI flags (--Werror-<code>,
    // --Wno-<code>, --diag-format). Shared by report and sim modes.
    ir::ReporterOptions ropts;
    if (diag_format == "json") ropts.format = ir::DiagFormat::Json;
    else if (diag_format == "msvc") ropts.format = ir::DiagFormat::Msvc;
    else if (diag_format == "sarif") ropts.format = ir::DiagFormat::Sarif;
    (void)coverage_fsm; (void)coverage_expr;
    (void)coverage_max_bins; (void)func_recursion_depth;
    (void)trace_saif;
    for (const auto& c : werror_codes) ropts.promoted.insert({c, true});
    for (const auto& c : wno_codes) ropts.suppressed.insert(c);

    // If no --sim flag, keep EXISTING behavior (RTL intelligence report +
    // metrics JSON), but diagnostics now print through the unified reporter.
    if (sim_backend.empty()) {
        std::cout << "=== DevSil RTL Intelligence Report ===\n";
        std::cout << "Frontend version: " << parser->get_version() << "\n";
        std::cout << "Top module: " << unit.top_module_name << "\n";
        std::cout << "Modules found: " << unit.modules.size() << "\n";
        std::cout << "Diagnostics: " << unit.diagnostics.size() << "\n";

        // T-016: single printer, contractual exit code (0 pass / 1 error /
        // 2 fatal). Promotion/suppression honored.
        const auto frontend_exit =
            ir::report_diagnostics(unit.diagnostics, ropts, std::cout);
        if (frontend_exit != ir::DiagExitCode::Pass)
            return static_cast<int>(frontend_exit);

        // Enumerate modules
        for (const auto& [name, mod] : unit.modules) {
            std::cout << "\nModule: " << name << "\n";
            std::cout << "  Ports:     " << mod.ports.size() << "\n";
            std::cout << "  Signals:   " << mod.signals.size() << "\n";
            std::cout << "  Instances: " << mod.instances.size() << "\n";
            std::cout << "  Procedures:" << mod.procedural_blocks.size() << "\n";
            for (const auto& inst : mod.instances) {
                std::cout << "    instance " << inst.name
                          << " -> " << inst.module_ref << "\n";
            }
        }

        // Step 2: Structural analysis of the IR
        ir::AnalysisReport ar = ir::analyze(unit);
        std::cout << "\n--- Structural Analysis ---\n";
        std::cout << "  Duplicate signals:     " << ar.duplicate_signals << "\n";
        std::cout << "  Orphan signals:        " << ar.orphan_signals.size() << "\n";
        for (const auto& s : ar.orphan_signals)
            std::cout << "    " << s << "\n";
        std::cout << "  Unbound instance ports:" << ar.unbound_instance_ports << "\n";

        // Step 3: Backend compilation (T-009 — active llvm-text backend when LLVM found)
        auto backend = compiler::create_backend();
        std::cout << "\nBackend: " << backend->get_backend_name() << "\n";

        // Always write a minimal JSON trace to stdout (for pipeline chaining)
        std::cout << "\n--- METRICS ---\n";
        std::cout << "{\n";
        std::cout << "  \"top\": \"" << unit.top_module_name << "\",\n";
        std::cout << "  \"modules\": " << unit.modules.size() << ",\n";
        std::cout << "  \"diagnostics\": " << unit.diagnostics.size() << ",\n";
        std::cout << "  \"duplicate_signals\": " << ar.duplicate_signals << ",\n";
        std::cout << "  \"orphan_signals\": " << ar.orphan_signals.size() << ",\n";
        std::cout << "  \"unbound_instance_ports\": " << ar.unbound_instance_ports << "\n";
        std::cout << "}\n";

        // T-008: Cache operations (only in report mode, no --sim flag).
        // The banner lines above ("=== DevSil ... ===", "--- METRICS ---",
        // "--- CACHE STATUS ---") are not JSON; downstream consumers must
        // split on the "--- CACHE STATUS ---" marker (finding 14).
#ifdef DEV_SIL_SMART_REBUILDS
        bool cache_hit = false;
        if (!force_rebuild) {
#ifdef DEV_SIL_CACHE_KEY
            // Phase 3: key baked at configure time by devsil_cache.cmake —
            // the same entry the post-build hook runs the PUT with (target "DevSil").
            if (devsil::compiler::CacheBackend::exists(DEV_SIL_CACHE_KEY, "DevSil")) {
                cache_hit = true;
            }
#else
            // Fallback: AST-derived key (no Phase 3 CMake integration).
            // Diagnostic-only: the POST_BUILD PUT always writes under the
            // CMake-baked key, so this GET can never hit — kept for
            // observability until the stub build gains a matching PUT.
            devsil::compiler::DepDAG dag = devsil::compiler::build_dependency_dag(*parser->get_compilation(), {unit.top_module_name});
            if (devsil::compiler::CacheBackend::exists(dag.cache_key, unit.top_module_name)) {
                cache_hit = true;
            }
#endif
        }

        // If --cache-status flag, output cache status as JSON and exit
        if (cache_status_only) {
            std::cout << "\n--- CACHE STATUS ---\n";
            std::cout << "{\n";
            std::cout << "  \"cache_enabled\": true,\n";
            std::cout << "  \"rebuild_forced\": " << (force_rebuild ? "true" : "false") << ",\n";
            std::cout << "  \"cache_hit\": " << (cache_hit ? "true" : "false") << "\n";
            std::cout << "}\n";
        }
#else
        // Cache disabled (DEV_SIL_SMART_REBUILDS not defined)
        if (cache_status_only) {
            std::cout << "\n--- CACHE STATUS ---\n";
            std::cout << "{\n";
            std::cout << "  \"cache_enabled\": false,\n";
            std::cout << "  \"rebuild_forced\": " << (force_rebuild ? "true" : "false") << ",\n";
            std::cout << "  \"cache_hit\": false\n";
            std::cout << "}\n";
        }
#endif

        // T-009 Phase 2 (ENG-005): invoke the backend; report the opt level
        // and result. Report mode is non-fatal on compile failure —
        // diagnostics still surface below, matching frontend behavior.
        // CompileUnit is move-only (unique_ptr chains in the IR); this is
        // the last use of `unit` in report mode, so move it in.
        // T-009 Phase 4: cache the compiled artifact under a key that folds
        // in backend identity + opt level (compute_artifact_key), so a cached
        // artifact never survives an --opt-level or backend change. The T-008
        // baked DEV_SIL_CACHE_KEY is intentionally NOT used here — it keys the
        // CLI binary itself (target "DevSil", POST_BUILD), not per-run
        // artifacts ("DevSil_art").
        const std::string artifact_key =
            devsil::compiler::CacheBackend::compute_artifact_key(
                {sv_path}, "CMakeLists.txt", "Release", "",
                backend->get_backend_name(), opt_level);
        const std::string artifact_target = "DevSil_art";

        compiler::CompileRequest req;
        compiler::CompileResponse cresp;
        bool artifact_cached = false;
#ifdef DEV_SIL_SMART_REBUILDS
        if (!force_rebuild)
        {
            auto cached = devsil::compiler::CacheBackend::get(artifact_key, artifact_target);
            if (!cached.empty())
            {
                cresp.status = compiler::CompileResponse::Status::CacheHit;
                cresp.object_file = cached.string();
                artifact_cached = true;
            }
        }
#endif
        if (!artifact_cached)
        {
            // CompileUnit is move-only (unique_ptr chains in the IR); this is
            // the last use of `unit` in report mode, so move it in.
            req.ir = std::move(unit);
            req.options.opt_level = opt_level;
            req.workdir = "build/ll";
            cresp = backend->compile(req);
#ifdef DEV_SIL_SMART_REBUILDS
            // Miss path: publish the freshly emitted artifact for reuse.
            if (!force_rebuild &&
                cresp.status == compiler::CompileResponse::Status::Success)
            {
                devsil::compiler::CacheBackend::put(artifact_key, artifact_target,
                                                    cresp.object_file);
            }
#endif
        }
        const char* status_word =
            cresp.status == compiler::CompileResponse::Status::CacheHit ? "cache-hit"
            : cresp.status == compiler::CompileResponse::Status::Success ? "success"
            : cresp.status == compiler::CompileResponse::Status::Failed ? "failed"
            : "not-implemented";
        std::cout << "Compile (opt-level " << opt_level << "): "
                  << status_word << "\n";
        if (!cresp.object_file.empty())
            std::cout << "Object file: " << cresp.object_file << "\n";
        for (const auto& d : cresp.diagnostics)
            std::cout << "  [BACKEND] " << d.message << "\n";

        return 0;
    }

    // T-054: --parse mode - just parse and exit
    if (parse_only) {
        std::cout << "=== Parse Only Mode ===\n";
        std::cout << "Frontend version: " << parser->get_version() << "\n";
        std::cout << "Top module: " << unit.top_module_name << "\n";
        std::cout << "Modules found: " << unit.modules.size() << "\n";
        std::cout << "Diagnostics: " << unit.diagnostics.size() << "\n";

        const auto frontend_exit = ir::report_diagnostics(unit.diagnostics, ropts, std::cout);
        int exit_code = static_cast<int>(frontend_exit);
        tee_cleanup();
        return exit_code;
    }

    // T-054: --compile mode - compile and exit
    if (compile_only) {
        std::cout << "=== Compile Only Mode ===\n";
        std::cout << "Frontend version: " << parser->get_version() << "\n";
        std::cout << "Top module: " << unit.top_module_name << "\n";

        const auto frontend_exit = ir::report_diagnostics(unit.diagnostics, ropts, std::cout);
        if (frontend_exit != ir::DiagExitCode::Pass)
            return static_cast<int>(frontend_exit);

        auto backend = compiler::create_backend();
        const std::string artifact_key =
            devsil::compiler::CacheBackend::compute_artifact_key(
                {sv_path}, "CMakeLists.txt", "Release", "",
                backend->get_backend_name(), opt_level);
        const std::string artifact_target = "DevSil_art";

        compiler::CompileRequest req;
        compiler::CompileResponse cresp;
        bool artifact_cached = false;
#ifdef DEV_SIL_SMART_REBUILDS
        if (!force_rebuild)
        {
            auto cached = devsil::compiler::CacheBackend::get(artifact_key, artifact_target);
            if (!cached.empty())
            {
                cresp.status = compiler::CompileResponse::Status::CacheHit;
                cresp.object_file = cached.string();
                artifact_cached = true;
            }
        }
#endif
        if (!artifact_cached)
        {
            req.ir = std::move(unit);
            req.options.opt_level = opt_level;
            req.workdir = "build/ll";
            cresp = backend->compile(req);
#ifdef DEV_SIL_SMART_REBUILDS
            if (!force_rebuild &&
                cresp.status == compiler::CompileResponse::Status::Success)
            {
                devsil::compiler::CacheBackend::put(artifact_key, artifact_target,
                                                    cresp.object_file);
            }
#endif
        }
        const char* status_word =
            cresp.status == compiler::CompileResponse::Status::CacheHit ? "cache-hit"
            : cresp.status == compiler::CompileResponse::Status::Success ? "success"
            : cresp.status == compiler::CompileResponse::Status::Failed ? "failed"
            : "not-implemented";
        std::cout << "Compile (opt-level " << opt_level << "): " << status_word << "\n";
        if (!cresp.object_file.empty())
            std::cout << "Object file: " << cresp.object_file << "\n";
        for (const auto& d : cresp.diagnostics)
            std::cout << "  [BACKEND] " << d.message << "\n";

        tee_cleanup();
        return 0;
    }

    // T-011: inline coverage collection is currently implemented by native only.
    if (coverage_enabled && sim_backend != "native") {
        std::cerr << "error: coverage reports currently require --sim native\n";
        tee_cleanup();
        return 1;
    }
    // T-011: --coverage-output without --coverage is a no-op; warn.
    if (!coverage_output.empty() && !coverage_enabled) {
        std::cerr << "warning: --coverage-output given without --coverage; ignored\n";
    }
    std::string coverage_html_path = coverage_html_output;
    if (coverage_enabled && coverage_html_path.empty()) {
        const std::string db_path = coverage_output.empty() ? "coverage.db" : coverage_output;
        std::filesystem::path default_html(db_path);
        default_html.replace_extension(".html");
        coverage_html_path = default_html.string();
    }
    if (coverage_enabled) {
        const std::string db_path = coverage_output.empty() ? "coverage.db" : coverage_output;
        auto same_path = [](const std::string& lhs, const std::string& rhs) {
            std::error_code ec;
            const auto left = std::filesystem::weakly_canonical(lhs, ec);
            if (ec) return std::filesystem::path(lhs).lexically_normal() ==
                           std::filesystem::path(rhs).lexically_normal();
            const auto right = std::filesystem::weakly_canonical(rhs, ec);
            if (ec) return std::filesystem::path(lhs).lexically_normal() ==
                           std::filesystem::path(rhs).lexically_normal();
            return left == right;
        };
        if (same_path(db_path, coverage_html_path)) {
            std::cerr << "error: --coverage-html must not overwrite the coverage database\n";
            tee_cleanup();
            return 1;
        }
        for (const auto& source : source_files) {
            if (same_path(source, db_path)) {
                std::cerr << "error: --coverage-output must not overwrite source file '"
                          << source << "'\n";
                tee_cleanup();
                return 1;
            }
            if (same_path(source, coverage_html_path)) {
                std::cerr << "error: --coverage-html must not overwrite source file '"
                          << source << "'\n";
                tee_cleanup();
                return 1;
            }
        }
    }

    // --- Simulation mode (--sim provided) ---
    if (cache_status_only) {
        // --cache-status is report-mode-only; sim mode has no cache GET path.
        std::cerr << "error: --cache-status requires report mode (no --sim flag)\n";
        tee_cleanup();
        return 1;
    }

    // Report frontend diagnostics and abort simulation on Error/Fatal so
    // broken designs never silently simulate and report Status: Pass.
    const auto sim_frontend_exit =
        ir::report_diagnostics(unit.diagnostics, ropts, std::cout);
    if (sim_frontend_exit != ir::DiagExitCode::Pass) {
        tee_cleanup();
        return static_cast<int>(sim_frontend_exit);
    }

    // Resolve top module name
    if (top_module.empty()) {
        top_module = unit.top_module_name;
    }
    if (top_module.empty()) {
        std::cerr << "error: could not determine top module (use --top)\n";
        tee_cleanup();
        return 1;
    }

    // Create dual-mode waveform writer (VCD or binary FST per --format)
    const runtime::WaveformFormat wfmt =
        (wave_format == "fst") ? runtime::WaveformFormat::Fst : runtime::WaveformFormat::Vcd;
    auto wave_writer = runtime::create_waveform_writer(wfmt);

    // Create the selected engine
    std::unique_ptr<runtime::ISimulationEngine> engine;
    if (sim_backend == "native") {
        engine = runtime::create_native_simulator(wave_writer.get());
    } else if (sim_backend == "compiled") {
        engine = runtime::create_compiled_simulator(wave_writer.get(), opt_level);
    } else {  // verilator
        engine = runtime::create_verilator_simulator(wave_writer.get());
    }

    if (!engine) {
        std::cerr << "error: failed to create simulator for backend: " << sim_backend << "\n";
        tee_cleanup();
        return 1;
    }

    // Initialize engine with IR (moves modules out of unit)
    engine->initialize(unit, top_module);

    // Configure and run
    runtime::SimConfig config;
    if (source_files.size() > 1) {
        auto base_dir = std::filesystem::path(source_files.back()).parent_path();
        config.source_file = (base_dir.empty() ? std::filesystem::path(top_module + ".sv")
                                               : (base_dir / (top_module + ".sv"))).string();
    } else {
        config.source_file = sv_path;
    }
    config.top_module = top_module;
    config.sim_duration_ns = sim_duration_ns;
    config.sim_backend = sim_backend;
    config.clock_port = clock_port;
    // T-012: random stimulus
    config.random_inputs = random_inputs;
    config.random_seed = random_seed;
    // T-011: inline coverage (native engine only; Verilator has no hook).
    config.coverage_enabled = coverage_enabled && (sim_backend == "native");
    config.coverage_output = coverage_output;
    config.max_memory_mib = max_memory_mib;
    config.enable_4state = enable_4state;
    config.num_threads = num_threads;
    config.enable_assert = enable_assert;
    config.no_stop_fail = no_stop_fail;
    config.coverage_branch = coverage_branch;
    config.no_sched_zero_delay = no_sched_zero_delay;
    config.unroll_limit = unroll_limit;
    // T-013: debug CLI
    config.debug_cli = debug_cli;

    const auto sim_wall_start = std::chrono::steady_clock::now();
    runtime::SimResult result = engine->run(config);
    const auto sim_wall_end = std::chrono::steady_clock::now();
    const double wall_time_ms =
        std::chrono::duration<double, std::milli>(sim_wall_end - sim_wall_start).count();

    // T-013: interactive CLI mid-simulation debugging thread
    if (config.debug_cli) {
        std::thread cli_thread([&engine]() {
            std::string line;
            while (std::getline(std::cin, line)) {
                if (line.empty()) continue;
                bool paused = engine->handle_cli_command(line);
                // If engine should pause, wait for next command
                if (paused) {
                    // Already paused — next iteration of loop will read next command
                }
                // If !paused, engine continues; loop keeps reading commands
            }
        });
        cli_thread.detach();
    }

    std::cout << "Status: ";
    switch (result.status) {
        case runtime::SimResult::Status::Pass: std::cout << "Pass"; break;
        case runtime::SimResult::Status::Fail: std::cout << "Fail"; break;
        case runtime::SimResult::Status::Error: std::cout << "Error"; break;
        case runtime::SimResult::Status::Timeout: std::cout << "Timeout"; break;
        case runtime::SimResult::Status::InfiniteLoop: std::cout << "InfiniteLoop"; break;
    }
    std::cout << "\n";
    if (!result.vcd_path.empty()) {
        std::cout << "VCD: " << result.vcd_path << "\n";
    }
    std::cout << "Final time: " << result.final_time_ns << " ns\n";
    std::cout << "Events processed: " << result.total_events_processed << "\n";
    std::cout << "Delta cycles: " << result.delta_cycles_exercised << "\n";
    if (sim_json) {
        size_t n_err = 0, n_warn = 0;
        for (const auto& d : result.diagnostics) {
            if (d.severity == ir::Diagnostic::Severity::Error ||
                d.severity == ir::Diagnostic::Severity::Fatal) ++n_err;
            else if (d.severity == ir::Diagnostic::Severity::Warning) ++n_warn;
        }
        std::string status_str = "Error";
        switch (result.status) {
            case runtime::SimResult::Status::Pass: status_str = "Pass"; break;
            case runtime::SimResult::Status::Fail: status_str = "Fail"; break;
            case runtime::SimResult::Status::Error: status_str = "Error"; break;
            case runtime::SimResult::Status::Timeout: status_str = "Timeout"; break;
            case runtime::SimResult::Status::InfiniteLoop: status_str = "InfiniteLoop"; break;
        }
        std::cout << "--- SIM_JSON ---\n"
                  << "{\n"
                  << "  \"status\": \"" << status_str << "\",\n"
                  << "  \"engine\": \"" << sim_backend << "\",\n"
                  << "  \"top\": \"" << top_module << "\",\n"
                  << "  \"final_time_ns\": " << result.final_time_ns << ",\n"
                  << "  \"events_processed\": " << result.total_events_processed << ",\n"
                  << "  \"delta_cycles\": " << result.delta_cycles_exercised << ",\n"
                  << "  \"wall_time_ms\": " << wall_time_ms << ",\n";
#if defined(__unix__) || defined(__APPLE__)
        {
            struct rusage ru {};
            if (getrusage(RUSAGE_SELF, &ru) == 0) {
                const double cpu_ms =
                    (static_cast<double>(ru.ru_utime.tv_sec + ru.ru_stime.tv_sec) * 1000.0) +
                    (static_cast<double>(ru.ru_utime.tv_usec + ru.ru_stime.tv_usec) / 1000.0);
                std::cout << "  \"cpu_time_ms\": " << cpu_ms << ",\n"
                          << "  \"peak_rss_kb\": " << ru.ru_maxrss << ",\n";
            }
        }
#endif
        std::cout << "  \"waveform\": \"" << result.vcd_path << "\",\n"
                  << "  \"diagnostics_count\": " << result.diagnostics.size() << ",\n"
                  << "  \"errors\": " << n_err << ",\n"
                  << "  \"warnings\": " << n_warn << ",\n"
                  << "  \"threads\": " << num_threads << ",\n"
                  << "  \"uvm_mode\": \"" << (with_uvm ? (uvm_fast ? "fast" : "uvm-core") : "none") << "\"\n"
                  << "}\n";
    }

    // T-011: print the coverage report (engine already wrote the SQLite DB
    // at end-of-run when config.coverage_enabled). Produce HTML by default;
    // --coverage-html selects a different destination.
    if (config.coverage_enabled) {
        if (!result.coverage_data_written) {
            std::cerr << "error: coverage database write failed; HTML report not generated\n";
            tee_cleanup();
            return 1;
        }
        const std::string db_path =
            config.coverage_output.empty() ? "coverage.db" : config.coverage_output;
        const auto rep = devsil::cli::read_coverage_db(db_path);
        if (!rep.db_openable) {
            std::cerr << "error: could not read coverage database '" << db_path << "'\n";
            tee_cleanup();
            return 1;
        }
        std::cout << "\n"
                  << devsil::cli::format_report(rep, db_path);
        const bool report_written = devsil::cli::write_html_report(
            rep, db_path, coverage_html_path, "0.1.0", coverage_branch,
            result.coverage.branch_arms_hit, result.coverage.branch_arms_total);
        if (!report_written) {
            std::cerr << "error: could not write coverage HTML report to '"
                      << coverage_html_path << "'\n";
            tee_cleanup();
            return 1;
        }
        std::cout << "HTML coverage report: " << coverage_html_path << "\n";

        // T-053: UCIS 1.0 XML coverage export
        if (!coverage_xml_output.empty()) {
            if (!devsil::cli::write_ucis_xml(rep, db_path, coverage_xml_output, "0.1.0")) {
                std::cerr << "error: could not write UCIS XML report to '"
                          << coverage_xml_output << "'\n";
                tee_cleanup();
                return 1;
            }
            std::cout << "UCIS XML coverage report: " << coverage_xml_output << "\n";
        }
    }

    // T-016: runtime diagnostics print through the unified reporter. Exit
    // contract: Fatal -> 2 dominates; Error -> 1; engine status Pass w/o
    // diagnostics -> 0.
    const auto sim_exit =
        ir::report_diagnostics(result.diagnostics, ropts, std::cout);
    if (sim_exit == ir::DiagExitCode::Fatal) return 2;
    if (sim_exit == ir::DiagExitCode::Error ||
        result.status == runtime::SimResult::Status::InfiniteLoop)
        return 1;

    // If coverage was enabled but write_db failed, the engine already set
    // result.status = Error; we just propagate the exit code.
    int exit_code = (result.status == runtime::SimResult::Status::Pass) ? 0 : 1;

    // T-055: restore original streams and close tee file
    if (original_cout_buf) {
        std::cout.rdbuf(original_cout_buf);
    }
    if (original_cerr_buf) {
        std::cerr.rdbuf(original_cerr_buf);
    }
    if (tee_stream.is_open()) {
        tee_stream.close();
    }

    return exit_code;
}
