// Fuzzing harness for Slang adapter entry point
// Build with: clang++ -fsanitize=fuzzer,address -std=c++20 -Iinclude -Isrc tests/tools/fuzz_adapter.cc build/libfrontend.a build/libdevsil_core.a -o fuzz_adapter

#include "frontend/adapter.h"
#include <cstdint>
#include <string>
#include <vector>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    if (size == 0 || size > 10000) return 0;
    
    std::string sv_input(reinterpret_cast<const char*>(data), size);
    
    // Write to temp file
    std::string temp_file = "/tmp/fuzz_input.sv";
    FILE* f = fopen(temp_file.c_str(), "w");
    if (!f) return 0;
    fwrite(data, 1, size, f);
    fclose(f);
    
    try {
        devsil::frontend::AdapterConfig cfg;
        cfg.source_files = {temp_file};
        cfg.include_dirs = {};
        cfg.defines = {};
        
        auto adapter = devsil::frontend::create_adapter();
        auto unit = adapter->parse(cfg.source_files, cfg.include_dirs, cfg.defines);
        
        // Exercise IR analysis
        devsil::ir::AnalysisReport report = devsil::ir::analyze(unit);
        
        // Exercise backend if available
        #ifdef DEV_SIL_BACKEND_REAL
        auto backend = devsil::compiler::create_backend();
        if (backend) {
            devsil::compiler::CompileRequest req;
            req.ir = std::move(unit);
            req.options.opt_level = 0;
            req.workdir = "/tmp/fuzz_build";
            auto resp = backend->compile(req);
        }
        #endif
        
    } catch (...) {
        // Ignore exceptions - fuzzer will catch crashes
    }
    
    remove(temp_file.c_str());
    return 0;
}
