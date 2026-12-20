cmake_minimum_required(VERSION 3.22)

# Vendored GTest (third_party/googletest, v1.15.2)
set(BUILD_GMOCK OFF CACHE BOOL "" FORCE)
set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
add_subdirectory(${CMAKE_SOURCE_DIR}/third_party/googletest ${CMAKE_BINARY_DIR}/third_party/googletest EXCLUDE_FROM_ALL)

function(add_devsil_test TARGET_NAME)
    add_executable(${TARGET_NAME} ${ARGN})
    target_link_libraries(${TARGET_NAME} PRIVATE devsil_core frontend backend runtime GTest::gtest_main)
endfunction()

# T-008: Cache tests require OpenSSL for SHA-256
find_package(OpenSSL QUIET)
find_package(slang QUIET)
if(OpenSSL_FOUND)
    function(add_devsil_cache_test TARGET_NAME)
        add_executable(${TARGET_NAME} ${ARGN})
        target_link_libraries(${TARGET_NAME} PRIVATE devsil_core frontend backend runtime OpenSSL::SSL OpenSSL::Crypto GTest::gtest_main)
        target_compile_definitions(${TARGET_NAME} PRIVATE DEV_SIL_SMART_REBUILDS)
        # Slang includes needed for dependency_analyzer.h (uses Slang AST)
        if(slang_FOUND)
            target_include_directories(${TARGET_NAME} PRIVATE ${slang_INCLUDE_DIRS})
        endif()
    endfunction()
else()
    # Stub version when OpenSSL not found
    function(add_devsil_cache_test TARGET_NAME)
        add_executable(${TARGET_NAME} ${ARGN})
        target_link_libraries(${TARGET_NAME} PRIVATE devsil_core frontend backend runtime GTest::gtest_main)
    endfunction()
endif()

add_devsil_test(ir_test unit/ir_test.cpp)
# T-016: unified diagnostics (severity funnel, promotion/suppression, formats)
add_devsil_test(diagnostics_test unit/diagnostics_test.cpp)
add_devsil_test(frontend_test unit/frontend_test.cpp)
# T-010: mixed-language (Verilog-via-Slang) unified-IR tests
add_devsil_test(mixed_lang_test unit/mixed_lang_test.cpp)
add_devsil_test(compiler_test unit/compiler_test.cpp)
# T-009 Phase 1: LLVM IR text emitter (no LLVM linkage)
add_devsil_test(llvm_emitter_test unit/llvm_emitter_test.cpp)
# LlvmTextEmitter lives in llvm_text_backend; add_devsil_test links 'backend'
# (stub on the LLVM-less path) which does not carry it
target_link_libraries(llvm_emitter_test PRIVATE llvm_text_backend)
add_devsil_test(simulator_test unit/simulator_test.cpp)
add_devsil_test(analysis_test unit/analysis_test.cpp)
# T-011 Phase 1: IR coverage_id + assign_coverage_ids
add_devsil_test(coverage_ir_test unit/coverage_ir_test.cpp)
# T-011 Phase 2: CoverageDatabase counters + SQLite write + LRU
add_devsil_test(coverage_engine_test unit/coverage_engine_test.cpp)
target_link_libraries(coverage_engine_test PRIVATE ${DEV_SIL_SQLITE3_LIB})
target_include_directories(coverage_engine_test PRIVATE ${DEV_SIL_SQLITE3_INCLUDE})
# T-011 Phase 4: end-to-end (engine -> DB -> report)
add_devsil_test(coverage_integration_test unit/coverage_integration_test.cpp)
target_link_libraries(coverage_integration_test PRIVATE ${DEV_SIL_SQLITE3_LIB})
target_link_libraries(coverage_integration_test PRIVATE cli)
target_include_directories(coverage_integration_test PRIVATE ${DEV_SIL_SQLITE3_INCLUDE})
add_devsil_test(verilator_engine_test unit/verilator_engine_test.cpp)
add_devsil_test(native_engine_test unit/native_engine_test.cpp)
add_devsil_test(native_verilator_parity_test unit/native_verilator_parity_test.cpp)
add_devsil_test(native_auto_clock_test unit/native_auto_clock_test.cpp)
# T-012: constraint-aware random solver (interval domains + rejection sampling)
add_devsil_test(random_solver_test unit/random_solver_test.cpp)

# T-013: interactive CLI mid-simulation debugging
add_devsil_test(interactive_cli_test unit/interactive_cli_test.cpp)

# T-FST: dual-mode VCD/FST waveform writer tests
add_devsil_test(waveform_writer_test unit/waveform_writer_test.cpp)

# UVM & IEEE 1800-2017 Conformance tests (EventRegion, UVM bridge, SV linter)
add_devsil_test(conformance_test unit/conformance_test.cpp)

# AI-016: Independent AI Engine tests
add_devsil_test(ai_engine_test unit/ai_engine_test.cpp)

# T-025: 4-state X/Z propagation and SV operators (case, always_latch)
add_devsil_test(sv_operators_4state_test unit/sv_operators_4state_test.cpp)

# T-026: live DPI-C Active-region queue & Observed-region SVA runtime
add_devsil_test(dpi_sva_runtime_test unit/dpi_sva_runtime_test.cpp)

# T-027..T-033 & AI-017..025: Commercial Roadmap verification suite
add_devsil_test(commercial_roadmap_test unit/commercial_roadmap_test.cpp)

# T-017: DPI-C toolchain, elaboration adapter, and runtime bridge
add_devsil_test(dpi_test unit/dpi_test.cpp)

# T-008: Cache and dependency analyzer tests
add_devsil_cache_test(cache_test unit/cache_test.cpp)
if(slang_FOUND)
    add_devsil_cache_test(dependency_analyzer_test unit/dependency_analyzer_test.cpp)
endif()

# Register tests with CTest
include(CTest)
add_test(NAME IR_TESTS COMMAND ir_test)
add_test(NAME Analysis_TESTS COMMAND analysis_test)
add_test(NAME Diagnostics_TESTS COMMAND diagnostics_test)
add_test(NAME Frontend_TESTS COMMAND frontend_test)
# T-010: mixed-language unified-IR tests; resolves tests/specimens from cwd
add_test(NAME MixedLang_TESTS COMMAND mixed_lang_test)
set_tests_properties(MixedLang_TESTS PROPERTIES
    WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
add_test(NAME Compiler_TESTS COMMAND compiler_test)
# T-009 Phase 1
add_test(NAME LlvEmitter_TESTS COMMAND llvm_emitter_test)
# T-009 Phase 3: machine-codegen tests — only when the machine backend target
# exists (LLVM_FOUND build); llvm_machine_backend carries the real LLVM
# linkage, 'backend' (stub path) does not
if(TARGET llvm_machine_backend)
    add_devsil_test(codegen_test unit/codegen_test.cpp)
    target_link_libraries(codegen_test PRIVATE llvm_machine_backend)
    add_test(NAME Codegen_TESTS COMMAND codegen_test)
    # T-009 Phase 5: link + execute the emitted .o, verify VCD value correctness
    add_devsil_test(codegen_native_vcd_test unit/codegen_native_vcd_test.cpp)
    target_link_libraries(codegen_native_vcd_test PRIVATE llvm_machine_backend)
    add_test(NAME CodegenNativeVcd_TESTS COMMAND codegen_native_vcd_test)
    # T-024: compiled-kernel runtime (.o -> .so -> dlopen -> sim)
    add_devsil_test(compiled_kernel_test unit/compiled_kernel_test.cpp)
    add_test(NAME CompiledKernel_TESTS COMMAND compiled_kernel_test)
endif()
add_test(NAME Simulator_TESTS COMMAND simulator_test)
add_test(NAME NativeEngine_TESTS COMMAND native_engine_test)
add_test(NAME NativeVerilatorParity_TESTS COMMAND native_verilator_parity_test)
add_test(NAME NativeAutoClock_TESTS COMMAND native_auto_clock_test)
# T-012
add_test(NAME RandomSolver_TESTS COMMAND random_solver_test)
# T-013
add_test(NAME InteractiveCLI_TESTS COMMAND interactive_cli_test)
# T-FST
add_test(NAME WaveformWriter_TESTS COMMAND waveform_writer_test)
# UVM & IEEE Conformance
add_test(NAME Conformance_TESTS COMMAND conformance_test)
set_tests_properties(Conformance_TESTS PROPERTIES
    WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
# AI-016
add_test(NAME AiEngine_TESTS COMMAND ai_engine_test)
# T-025
add_test(NAME SvOperators4State_TESTS COMMAND sv_operators_4state_test)
# T-026
add_test(NAME DpiSvaRuntime_TESTS COMMAND dpi_sva_runtime_test)
# T-027..T-033 & AI-017..025
add_test(NAME CommercialRoadmap_TESTS COMMAND commercial_roadmap_test)
# T-017
add_test(NAME DPI_TESTS COMMAND dpi_test)
set_tests_properties(DPI_TESTS PROPERTIES
    WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
if(slang_FOUND)
    add_test(NAME DependencyAnalyzer_TESTS COMMAND dependency_analyzer_test)
endif()
add_test(NAME Cache_TESTS COMMAND cache_test)
# T-011 Phase 1
add_test(NAME CoverageIR_TESTS COMMAND coverage_ir_test)
# T-011 Phase 2
add_test(NAME CoverageEngine_TESTS COMMAND coverage_engine_test)
# T-011 Phase 4
add_test(NAME CoverageIntegration_TESTS COMMAND coverage_integration_test)
# T-005: the driver resolves specimens relative to the source root.
add_test(NAME VerilatorEngine_TESTS COMMAND verilator_engine_test)
set_tests_properties(VerilatorEngine_TESTS PROPERTIES
    WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
set_tests_properties(NativeEngine_TESTS PROPERTIES
    WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
set_tests_properties(NativeVerilatorParity_TESTS PROPERTIES
    WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
