cmake_minimum_required(VERSION 3.22)
# C is enabled only so LLVM's package files can run their C compile probes
# (FFI/Terminfo via check_c_source_compiles); DevSil code is C++20.
project(DevSil VERSION 0.1.0 LANGUAGES C CXX)

# Set C++20 as required standard per project policy
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Find Slang and LLVM; fall back to stubs if unavailable (dependency report step)
list(APPEND CMAKE_PREFIX_PATH "${CMAKE_CURRENT_SOURCE_DIR}/third_party/slang-install")
set(SLANG_INSTALL_REQUIRED FALSE)
find_package(slang QUIET)
if(NOT slang_FOUND)
    message(WARNING "Slang not found — building with stub frontend adapter")
    set(SLANG_INSTALL_REQUIRED TRUE)
endif()

set(LLVM_INSTALL_REQUIRED FALSE)
# T-009 Phase 3: machine codegen needs the full dylib component set (execution
# engine, codegen, target, bit writer, object). Support/Analysis stay for Phase 1.
find_package(LLVM QUIET COMPONENTS Support Analysis Core CodeGen AsmPrinter
             Target BitWriter Object ExecutionEngine MCJIT OrcJIT
             RuntimeDyld Passes LTO)
if(NOT LLVM_FOUND)
    message(WARNING "LLVM not found — building with stub backend emitter")
    set(LLVM_INSTALL_REQUIRED TRUE)
endif()

message(STATUS "")
message(STATUS "=== Dependency Status ===")
message(STATUS "  slang:     ${slang_FOUND} (installed: $<NOT:${SLANG_INSTALL_REQUIRED}>)")
message(STATUS "  llvm:      ${LLVM_FOUND} (installed: $<NOT:${LLVM_INSTALL_REQUIRED}>)")
if(SLANG_INSTALL_REQUIRED OR LLVM_INSTALL_REQUIRED)
    message(STATUS "ACTION REQUIRED: Install missing dependencies before Phase 4:")
    if(SLANG_INSTALL_REQUIRED)
        message(STATUS "  - slang: vcpkg install slang:x64-linux")
    endif()
    if(LLVM_INSTALL_REQUIRED)
        message(STATUS "  - llvm:  apt install llvm-dev or vcpkg install llvm")
    endif()
    message(STATUS "")
endif()

# Adopted from eda-platform: optional build-time instrumentation modules.
include(cmake/Sanitizers.cmake)
include(cmake/Coverage.cmake)

# T-011: vendored SQLite (third_party/sqlite/ — header + static lib, no system
# dep). Path vars visible to src/ and tests/ subdirectories.
set(DEV_SIL_SQLITE3_INCLUDE ${CMAKE_CURRENT_SOURCE_DIR}/third_party/sqlite)
set(DEV_SIL_SQLITE3_LIB ${CMAKE_CURRENT_SOURCE_DIR}/third_party/sqlite/libsqlite3.a)

# T-008 Phase 3: Smart Rebuilds — configure-time cache key (.cache_key) and
# post-build cache PUT; called on the DevSil target in src/CMakeLists.txt.
include(cmake/devsil_cache.cmake)

add_subdirectory(src)
install(PROGRAMS "${CMAKE_CURRENT_SOURCE_DIR}/scripts/devsil" DESTINATION bin)
enable_testing()
add_subdirectory(tests)
