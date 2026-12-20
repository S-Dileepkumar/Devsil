# T-008 Phase 3 — Smart Rebuilds CMake integration (MISSION_T-008.md).
# Configure-time content-addressed cache key, reconfigure compare, post-build
# cache PUT into ~/.cache/devsil/<key>/.
#
# Key recipe mirrors CacheBackend::compute_cache_key (src/compiler/cache.h):
#   SHA-256( len-prefixed(sorted source file contents) || CMakeLists.txt content
#            || build_type || extra_flags )
# Each field is encoded "len:content" (string(LENGTH) + APPEND here; the C++
# side uses std::to_string(size) + ':') so concatenations are unambiguous.
# The C++ and CMake schemes MUST stay byte-identical.
# Source set: src/main.cpp + tests/specimens/*.sv (sorted).
# The key is baked into the CLI as DEV_SIL_CACHE_KEY so the runtime GET
# (src/main.cpp) and the build-time PUT read/write the same cache entry —
# one derivation point, no drift between CMake and CLI recipes.

function(devsil_setup_smart_rebuilds TARGET_NAME)
    # 1. Compute the content-addressed key (same byte stream as cache.h).
    file(GLOB DEVSIL_SPECIMENS LIST_DIRECTORIES false CONFIGURE_DEPENDS
         "${CMAKE_SOURCE_DIR}/tests/specimens/*.sv")
    set(DEVSIL_SRC_FILES "${CMAKE_SOURCE_DIR}/src/main.cpp" ${DEVSIL_SPECIMENS})
    list(SORT DEVSIL_SRC_FILES)

    set(DEVSIL_MATERIAL "")
    foreach(DEVSIL_F IN LISTS DEVSIL_SRC_FILES)
        file(READ "${DEVSIL_F}" DEVSIL_CONTENT)
        string(LENGTH "${DEVSIL_CONTENT}" DEVSIL_LEN)
        string(APPEND DEVSIL_MATERIAL "${DEVSIL_LEN}:${DEVSIL_CONTENT}")
    endforeach()

    file(READ "${CMAKE_SOURCE_DIR}/CMakeLists.txt" DEVSIL_CONTENT)
    string(LENGTH "${DEVSIL_CONTENT}" DEVSIL_LEN)
    string(APPEND DEVSIL_MATERIAL "${DEVSIL_LEN}:${DEVSIL_CONTENT}")

    # build_type and extra_flags as two separate fields (byte-identical with
    # the C++ append_field(build_type); append_field(extra_flags) pair).
    string(LENGTH "${CMAKE_BUILD_TYPE}" DEVSIL_LEN)
    string(APPEND DEVSIL_MATERIAL "${DEVSIL_LEN}:${CMAKE_BUILD_TYPE}")
    string(LENGTH "${CMAKE_CXX_FLAGS}" DEVSIL_LEN)
    string(APPEND DEVSIL_MATERIAL "${DEVSIL_LEN}:${CMAKE_CXX_FLAGS}")
    string(SHA256 DEVSIL_CACHE_KEY "${DEVSIL_MATERIAL}")

    # 2. Reconfigure compare: report key change (implies full rebuild).
    set(DEVSIL_KEY_FILE "${CMAKE_BINARY_DIR}/.cache_key")
    if(EXISTS "${DEVSIL_KEY_FILE}")
        file(READ "${DEVSIL_KEY_FILE}" DEVSIL_OLD_KEY)
        if(NOT DEVSIL_OLD_KEY STREQUAL DEVSIL_CACHE_KEY)
            message(STATUS "DevSil cache key changed; full rebuild required "
                           "(old ${DEVSIL_OLD_KEY}, new ${DEVSIL_CACHE_KEY})")
        endif()
    endif()
    file(WRITE "${DEVSIL_KEY_FILE}" "${DEVSIL_CACHE_KEY}")

    # 3. Bake the key into the CLI so runtime GET uses the same entry.
    target_compile_definitions(${TARGET_NAME} PRIVATE
        "DEV_SIL_CACHE_KEY=\"${DEVSIL_CACHE_KEY}\"")

    # 4. Build-time PUT script: copy the built binary into the cache dir and
    #    write the artifact hash file (Phase 3 post-build hook). Skipped (with
    #    a warning, not a build failure) when HOME is unavailable.
    set(DEVSIL_PUT_SCRIPT "${CMAKE_BINARY_DIR}/devsil_cache_put.cmake")
    file(WRITE "${DEVSIL_PUT_SCRIPT}" [=[
if(NOT DEFINED DEV_ARTIFACT OR NOT DEFINED DEV_CACHE_KEY OR NOT DEFINED DEV_TARGET)
    message(FATAL_ERROR "devsil_cache_put: missing -D arguments")
endif()
if(NOT DEFINED ENV{HOME})
    message(WARNING "devsil_cache_put: HOME not set; skipping cache PUT")
    return()
endif()
if(DEFINED ENV{XDG_CACHE_HOME})
    set(DEV_CACHE_BASE "$ENV{XDG_CACHE_HOME}")
else()
    set(DEV_CACHE_BASE "$ENV{HOME}/.cache")
endif()
set(DEV_CACHE_DIR "${DEV_CACHE_BASE}/devsil/${DEV_CACHE_KEY}")
file(MAKE_DIRECTORY "${DEV_CACHE_DIR}")
# Atomic publish: write to a temp file, then rename over the destination
# (file(RENAME) replaces atomically) so a crashed POST_BUILD can never leave
# a truncated artifact in the cache.
set(DEV_TMP_ART "${DEV_CACHE_DIR}/${DEV_TARGET}.o.tmp")
file(COPY_FILE "${DEV_ARTIFACT}" "${DEV_TMP_ART}")
file(RENAME "${DEV_TMP_ART}" "${DEV_CACHE_DIR}/${DEV_TARGET}.o")
file(SHA256 "${DEV_ARTIFACT}" DEV_ART_HASH)
file(WRITE "${DEV_CACHE_DIR}/${DEV_TARGET}.sha256" "${DEV_ART_HASH}  ${DEV_TARGET}\n")
]=])

    add_custom_command(TARGET ${TARGET_NAME} POST_BUILD
        COMMAND ${CMAKE_COMMAND}
                -DDEV_ARTIFACT=$<TARGET_FILE:${TARGET_NAME}>
                -DDEV_CACHE_KEY=${DEVSIL_CACHE_KEY}
                -DDEV_TARGET=${TARGET_NAME}
                -P "${DEVSIL_PUT_SCRIPT}"
        VERBATIM)
endfunction()
