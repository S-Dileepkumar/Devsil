#pragma once
// c_toolchain.h — C/C++ toolchain adapter for DevSim DPI/C compilation
// T-017: external-process boundary (same discipline as Verilator):
// compile .c/.cpp sources out-of-tree into build/dpi/ with dependency tracking.
// Never link .c/.cpp objects into the DevSil binary itself.

#include <string>
#include <vector>
#include <map>

namespace devsil {
namespace compiler {

// Configuration for a C/C++ compilation unit
struct CToolchainConfig {
    std::string source_file;      // Path to .c or .cpp file
    std::string output_dir;       // Output directory (e.g. build/dpi/)
    std::string compiler;         // Optional: override default cc/g++
    std::string include_dirs;     // Semicolon-separated include paths
    std::string defines;          // Optional: -DFOO=bar flags
    std::string extra_flags;      // Optional: extra flags for the compiler
    bool optimize = true;         // Optimization level (O2 default)
};

// Compilation result
struct CCompilationResult {
    bool success = false;
    std::string object_file;     // Path to emitted .o file
    std::string error_message;   // Error text if success == false
    std::string cache_key;       // SHA-256 based key for caching (T-008)
};

// Dependency information for T-008 cache integration
struct CDepInfo {
    std::string source_file;
    std::string cache_key;       // Folded key including source mtime, includes, defines
    std::string object_file;     // emitted object path
};

// Locate the system C compiler (cc or gcc)
std::string locate_compiler(const std::string& override = "");

// Attempt to compile a C/C++ source file to an object file
// Returns result with success/failure, object path, and cache key
CCompilationResult compile_source(const CToolchainConfig& config);

// Dependency analysis for cache integration (T-008)
// Computes a cached key that folds in source file content, includes, and defines
// Returns empty cache_key if compilation should be skipped (no change)
std::string compute_cache_key(const CDepInfo& dep_info);

// Verify that the compiled object does not link into the DevSil binary
// (GPLv2 boundary check — same discipline as Verilator)
bool verify_gplv2_boundary(const std::string& object_file);

}  // namespace compiler
}  // namespace devsil