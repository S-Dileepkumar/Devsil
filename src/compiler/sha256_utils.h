//------------------------------------------------------------------------------
// sha256_utils.h
// T-008 Smart Rebuilds - SHA-256 Utility Functions
//
// Shared helper for computing SHA-256 hash hex strings.
// Used by cache.h and dependency_analyzer.h.
//
// Style: Allman braces, 4-space indent, 100-column limit, RAII, no raw new/delete.
//------------------------------------------------------------------------------
#pragma once

#include <string>
#include <string_view>

// OpenSSL is only linked into targets that define DEV_SIL_SMART_REBUILDS
// (see src/CMakeLists.txt and tests/CMakeLists.txt); keep stub builds compilable.
#ifdef DEV_SIL_SMART_REBUILDS
#include <openssl/sha.h>

namespace devsil::compiler::sha256_detail
{

/// Compute SHA-256 hash and return as 64-char hex string.
/// (Not noexcept: returns an allocating std::string.)
inline std::string hex(std::string_view data)
{
    unsigned char hash[SHA256_DIGEST_LENGTH];
    SHA256(reinterpret_cast<const unsigned char*>(data.data()),
           data.size(),
           hash);

    std::string result;
    result.reserve(SHA256_DIGEST_LENGTH * 2);
    static constexpr char hex_chars[] = "0123456789abcdef";
    for (int i = 0; i < SHA256_DIGEST_LENGTH; ++i)
    {
        result.push_back(hex_chars[hash[i] >> 4]);
        result.push_back(hex_chars[hash[i] & 0x0F]);
    }
    return result;
}

} // namespace devsil::compiler::sha256_detail
#else
namespace devsil::compiler::sha256_detail
{

inline std::string hex(std::string_view)
{
    return "";
}

} // namespace devsil::compiler::sha256_detail
#endif // DEV_SIL_SMART_REBUILDS