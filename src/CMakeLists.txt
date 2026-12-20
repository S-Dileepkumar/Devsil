cmake_minimum_required(VERSION 3.22)

# Import compiler warning settings
include(${CMAKE_CURRENT_SOURCE_DIR}/../cmake/CompilerWarnings.cmake)

# Try to link real Slang + LLVM adapters; fall back to stubs otherwise.
set(SLANG_FOUND FALSE)
set(LLVM_FOUND FALSE)

# Use FindSlang.cmake module from cmake/ directory
list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/../cmake")
find_package(slang QUIET)
if(slang_FOUND)
    set(SLANG_FOUND TRUE)
endif()

find_package(LLVM QUIET COMPONENTS Support Analysis Core CodeGen AsmPrinter
             Target BitWriter Object ExecutionEngine MCJIT OrcJIT
             RuntimeDyld Passes LTO)
if(LLVM_FOUND)
    set(LLVM_FOUND TRUE)
endif()

message(STATUS "DevSil slang support: ${SLANG_FOUND}")
message(STATUS "DevSil LLVM support:  ${LLVM_FOUND}")

# T-008: Find OpenSSL for SHA-256 cache key computation
find_package(OpenSSL QUIET)
if(OpenSSL_FOUND)
    message(STATUS "DevSil cache support: OpenSSL found")
else()
    message(STATUS "DevSil cache support: OpenSSL not found (stub mode)")
endif()

# Core library: IR headers + structural analysis + diagnostics + engine
add_library(devsil_core STATIC
    core/analysis.cc
    core/diagnostics.cc
    core/engine/engine.cc
    core/engine/checks.cc
    uvm/uvm_extractor.cc
    lint/sv_linter.cc
    ai/ai_engine.cc
)
target_include_directories(devsil_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
devsil_set_target_warnings(devsil_core)

# Frontend
if(SLANG_FOUND)
    add_library(frontend STATIC frontend/slang_adapter.cc frontend/dpi_adapter.cc)
    target_link_libraries(frontend PUBLIC devsil_core slang::slang)
    target_compile_definitions(frontend PRIVATE DEV_SIL_FRONTEND_REAL)
else()
    add_library(frontend STATIC frontend/stub_frontend.cc frontend/dpi_adapter.cc)
    target_compile_definitions(frontend PRIVATE DEV_SIL_FRONTEND_STUB)
endif()
devsil_set_target_warnings(frontend)

# T-009 Phase 1: pure-text .ll emitter — always built, zero LLVM linkage
add_library(llvm_text_backend STATIC compiler/llvm_emitter.cc)
target_link_libraries(llvm_text_backend PRIVATE devsil_core)
devsil_set_target_warnings(llvm_text_backend)

# Compiler
if(LLVM_FOUND)
    add_library(backend STATIC compiler/llvm_backend_factory.cc compiler/c_toolchain.cc)
    target_link_libraries(backend PRIVATE devsil_core llvm_text_backend LLVM)
    target_compile_definitions(backend PRIVATE DEV_SIL_BACKEND_REAL)
else()
    add_library(backend STATIC compiler/stub_backend.cc compiler/c_toolchain.cc)
    target_link_libraries(backend PRIVATE devsil_core)
    target_compile_definitions(backend PRIVATE DEV_SIL_BACKEND_STUB)
endif()
devsil_set_target_warnings(backend)

# T-009 Phase 3: real machine-code emitter — real llvm::Module + PassBuilder,
# object-file emission. Separate target so the pinned "llvm-text" default in
# create_backend() stays unchanged (llvm_backend_factory.cc is untouched).
if(LLVM_FOUND)
    add_library(llvm_machine_backend STATIC compiler/llvm_machine_emitter.cc)
    target_link_libraries(llvm_machine_backend PRIVATE devsil_core LLVM)
    # Debian/Ubuntu: the imported LLVM target is link-only, and
    # LLVM_INCLUDE_DIRS unwinds to a non-existent "/include". Derive the real
    # include root from LLVM_DIR: .../cmake -> one level up is the LLVM
    # install prefix (.../llvm-18), whose include/ holds the headers.
    get_filename_component(_llvm_prefix "${LLVM_DIR}/.." ABSOLUTE)
    # SYSTEM: suppress -Wall/-Wextra/-Werror inside LLVM's own headers
    # (PassBuilder.h instantiation trips -Wunused-parameter in DenseMap.h).
    target_include_directories(llvm_machine_backend SYSTEM PRIVATE
        "${_llvm_prefix}/include")
    target_compile_definitions(llvm_machine_backend PRIVATE DEV_SIL_BACKEND_REAL)
    devsil_set_target_warnings(llvm_machine_backend)
endif()

# T-011: vendored SQLite static lib (public domain; no system dep, no install).
# Header + lib live in third_party/sqlite/ (3.45.1, extracted from the distro
# libsqlite3-dev package — see eda-platform/docs/management/). Consumers link
# the file path directly; the path variable is defined at the top-level
# CMakeLists.txt so tests/ can see it.

# Runtime (static lib: sqlite3 symbols resolve at final-exe link time, so no
# link here — the consumer provides DEV_SIL_SQLITE3_LIB).
add_library(runtime STATIC runtime/simulator.cc runtime/vcd_writer.cc
                           runtime/fst_writer.cc
                           runtime/verilator_engine.cc runtime/native_engine.cc
                           runtime/compiled_kernel.cc
                           runtime/sv_oop_runtime.cc
                           runtime/coverage.cc
                           runtime/dpi_runtime.cc
                           sim/random_solver.cc)
if(LLVM_FOUND)
    target_link_libraries(runtime
        PRIVATE devsil_core llvm_machine_backend
        PUBLIC ${DEV_SIL_SQLITE3_LIB} ${CMAKE_DL_LIBS})
    target_compile_definitions(runtime PRIVATE DEV_SIL_BACKEND_REAL)
else()
    target_link_libraries(runtime
        PRIVATE devsil_core
        PUBLIC ${DEV_SIL_SQLITE3_LIB} ${CMAKE_DL_LIBS})
endif()
target_include_directories(runtime PRIVATE ${DEV_SIL_SQLITE3_INCLUDE})
target_include_directories(runtime INTERFACE
    ${DEV_SIL_SQLITE3_INCLUDE})
target_compile_features(runtime PRIVATE cxx_std_20)
devsil_set_target_warnings(runtime)

# T-011 Phase 3: coverage report CLI (reads the coverage SQLite DB, prints a
# human-readable summary — VER-007 "devsil report --coverage" counts).
add_library(cli STATIC cli/coverage_report.cc)
target_link_libraries(cli PRIVATE ${DEV_SIL_SQLITE3_LIB})
target_include_directories(cli PRIVATE ${DEV_SIL_SQLITE3_INCLUDE})
devsil_set_target_warnings(cli)

# Main executable
add_executable(DevSil main.cpp)
target_link_libraries(DevSil PRIVATE devsil_core frontend backend runtime cli)

# T-008: Smart Rebuilds - cache key computation and dependency analysis
# Enable DEV_SIL_SMART_REBUILDS when both Slang and OpenSSL are found
if(SLANG_FOUND AND OpenSSL_FOUND)
    target_compile_definitions(DevSil PRIVATE DEV_SIL_SMART_REBUILDS)
    target_link_libraries(DevSil PRIVATE OpenSSL::SSL OpenSSL::Crypto)
    # T-008 Phase 3: configure-time .cache_key + baked key + post-build cache PUT
    devsil_setup_smart_rebuilds(DevSil)
endif()

install(TARGETS DevSil RUNTIME DESTINATION bin)
