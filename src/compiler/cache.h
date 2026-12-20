//------------------------------------------------------------------------------
// cache.h
// T-008 Smart Rebuilds - Content-Addressed Cache Layer
//
// Provides cache GET/PUT operations for incremental compilation.
// Cache key = SHA-256 hex string derived from source files + CMakeLists.txt + flags.
// Storage location: ~/.cache/devsil/<sha>/<top_module>.o or DevSil binary.
//
// Gate: DEV_SIL_SMART_REBUILDS for real cache; stub implementation otherwise.
// Style: Allman braces, 4-space indent, 100-column limit, RAII, no raw new/delete.
//------------------------------------------------------------------------------
#pragma once

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "sha256_utils.h"

namespace devsil::compiler
{

/// Cache storage backend interface.
/// Implementations handle filesystem operations; callers check existence/validity.
class CacheBackend
{
public:
    virtual ~CacheBackend() = default;

    /// Compute cache key from source files and build configuration.
    /// Key = SHA-256(hash(src/main.cpp) || sorted_hash(tests/specimens/*.sv)
    ///                 || hash(CMakeLists.txt) || compiler_flags)
    static std::string compute_cache_key(
        const std::vector<std::string>& source_files,
        const std::string& cmake_lists_path,
        const std::string& build_type,
        const std::string& extra_flags);

    /// Compute a cache key for a compiled backend artifact (T-009 Phase 4):
    /// the T-008 key material plus backend identifier and opt level, so a
    /// cached .o/.ll never survives an --opt-level change or backend switch.
    static std::string compute_artifact_key(
        const std::vector<std::string>& source_files,
        const std::string& cmake_lists_path,
        const std::string& build_type,
        const std::string& extra_flags,
        const std::string& backend_identifier,
        int opt_level);

    /// Get the cache directory path for a given key.
    /// Returns: $XDG_CACHE_HOME/devsil/<sha>/ (XDG fallback chain in def).
    static std::filesystem::path cache_dir_for_key(const std::string& sha_hex);

    /// Check if a cached artifact exists for the given key and target.
    [[nodiscard]] static bool exists(
        const std::string& sha_hex,
        const std::string& target_name);

    /// Store an artifact (object file or binary) in the cache.
    /// Returns true on success, false on failure.
    static bool put(
        const std::string& sha_hex,
        const std::string& target_name,
        const std::filesystem::path& artifact_path);

    /// Retrieve a cached artifact path.
    /// Returns empty path if not found.
    static std::filesystem::path get(
        const std::string& sha_hex,
        const std::string& target_name);

    /// Invalidate cached entry for the given key and target.
    static void invalidate(
        const std::string& sha_hex,
        const std::string& target_name);
};

/// Inline implementation of cache directory resolution.
inline std::filesystem::path CacheBackend::cache_dir_for_key(const std::string& sha_hex)
{
    const char* cache_home = std::getenv("XDG_CACHE_HOME");
    if (cache_home)
    {
        return std::filesystem::path(cache_home) / "devsil" / sha_hex;
    }
    // HOME may be unset (services, cron) — construct() from nullptr is UB.
    const char* home = std::getenv("HOME");
    if (!home)
    {
        return std::filesystem::temp_directory_path() / "devsil" / sha_hex;
    }
    return std::filesystem::path(home) / ".cache" / "devsil" / sha_hex;
}

/// Check if a cached artifact exists for the given key and target.
inline bool CacheBackend::exists(
    const std::string& sha_hex,
    const std::string& target_name)
{
#ifdef DEV_SIL_SMART_REBUILDS
    auto cache_path = cache_dir_for_key(sha_hex);
    std::string filename = target_name + ".o";
    std::error_code ec;
    return std::filesystem::exists(cache_path / filename, ec);
#else
    return false;
#endif
}

/// Store an artifact in the cache.
inline bool CacheBackend::put(
    const std::string& sha_hex,
    const std::string& target_name,
    const std::filesystem::path& artifact_path)
{
#ifdef DEV_SIL_SMART_REBUILDS
    auto cache_path = cache_dir_for_key(sha_hex);
    std::filesystem::path dest = cache_path / (target_name + ".o");

    // Create cache directory if needed.
    // Note: create_directories returns false if directory already exists, even on success.
    // So we must check the error_code, not the return value.
    std::error_code ec;
    std::filesystem::create_directories(cache_path, ec);
    if (ec)
    {
        return false;
    }

    // Copy artifact to cache location.
    return std::filesystem::copy_file(artifact_path, dest,
        std::filesystem::copy_options::overwrite_existing, ec);
#else
    (void)sha_hex;
    (void)target_name;
    (void)artifact_path;
    return false;
#endif
}

/// Retrieve a cached artifact path.
inline std::filesystem::path CacheBackend::get(
    const std::string& sha_hex,
    const std::string& target_name)
{
#ifdef DEV_SIL_SMART_REBUILDS
    auto cache_path = cache_dir_for_key(sha_hex);
    std::filesystem::path cached = cache_path / (target_name + ".o");
    std::error_code ec;
    if (std::filesystem::exists(cached, ec) && !ec)
    {
        return cached;
    }
    return {};
#else
    (void)sha_hex;
    (void)target_name;
    return {};
#endif
}

/// Invalidate cached entry for the given key and target.
inline void CacheBackend::invalidate(
    const std::string& sha_hex,
    const std::string& target_name)
{
#ifdef DEV_SIL_SMART_REBUILDS
    auto cache_path = cache_dir_for_key(sha_hex);
    std::filesystem::path cached = cache_path / (target_name + ".o");
    std::error_code ec;
    std::filesystem::remove(cached, ec);
#else
    (void)sha_hex;
    (void)target_name;
#endif
}

/// Build the length-prefixed key material shared by compute_cache_key and
/// compute_artifact_key. This scheme must match cmake/devsil_cache.cmake
/// byte-for-byte ("len:content" per field).
inline std::string build_key_material(
    const std::vector<std::string>& source_files,
    const std::string& cmake_lists_path,
    const std::string& build_type,
    const std::string& extra_flags)
{
    std::string key_material;

    // Hash each source file content in sorted order for determinism.
    std::vector<std::string> sorted_files = source_files;
    std::sort(sorted_files.begin(), sorted_files.end());

    // Length-prefix helper: "len:content" — mirrors string(LENGTH)+APPEND in
    // devsil_cache.cmake. Captures must not change between files.
    auto append_field = [&key_material](const std::string& content)
    {
        key_material += std::to_string(content.size());
        key_material += ':';
        key_material += content;
    };

    for (const auto& file : sorted_files)
    {
        std::ifstream in(file, std::ios::binary);
        if (!in)
        {
            // Fail loudly: a silently skipped file yields a stale key for a
            // partial build (finding 5).
            throw std::runtime_error("compute_cache_key: cannot open source file: " + file);
        }
        // Read file contents and hash them for cache key material.
        std::string content((std::istreambuf_iterator<char>(in)),
                            std::istreambuf_iterator<char>());
        append_field(content);
    }

    // Include CMakeLists.txt content.
    std::ifstream cmake_in(cmake_lists_path, std::ios::binary);
    if (cmake_in)
    {
        std::string cmake_content((std::istreambuf_iterator<char>(cmake_in)),
                                  std::istreambuf_iterator<char>());
        append_field(cmake_content);
    }

    // Include build configuration flags.
    append_field(build_type);
    append_field(extra_flags);
    return key_material;
}

/// Compute cache key from source files and build configuration.
/// Key material fields are length-prefixed ("len:content") so that adjacent
/// concatenations are unambiguous ("ab"+"c" != "a"+"bc") — this scheme must
/// match cmake/devsil_cache.cmake byte-for-byte.
inline std::string CacheBackend::compute_cache_key(
    const std::vector<std::string>& source_files,
    const std::string& cmake_lists_path,
    const std::string& build_type,
    const std::string& extra_flags)
{
    return sha256_detail::hex(build_key_material(
        source_files, cmake_lists_path, build_type, extra_flags));
}

/// Compute a compiled-artifact key (T-009 Phase 4): T-008 key material plus
/// backend identifier and opt level appended as two extra length-prefixed
/// fields. Distinct opt levels / backends therefore yield distinct keys, so
/// a cached .o/.ll is never served for a different --opt-level.
inline std::string CacheBackend::compute_artifact_key(
    const std::vector<std::string>& source_files,
    const std::string& cmake_lists_path,
    const std::string& build_type,
    const std::string& extra_flags,
    const std::string& backend_identifier,
    int opt_level)
{
    std::string material = build_key_material(
        source_files, cmake_lists_path, build_type, extra_flags);
    auto append = [&material](const std::string& s)
    {
        material += std::to_string(s.size());
        material += ':';
        material += s;
    };
    append(backend_identifier);
    append(std::to_string(opt_level));
    return sha256_detail::hex(material);
}

} // namespace devsil::compiler