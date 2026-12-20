//------------------------------------------------------------------------------
// cache_test.cpp - T-008 Smart Rebuilds - Cache Backend Tests
//
// Tests for CacheBackend compute_cache_key, exists, put, get, invalidate.
// Gated by DEV_SIL_SMART_REBUILDS for testing real cache operations.
//------------------------------------------------------------------------------

#include <gtest/gtest.h>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <stdexcept>

#include "compiler/cache.h"

namespace devsil::compiler::test
{

class CacheTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        test_dir = std::filesystem::temp_directory_path() / "devsil_cache_test";
        std::filesystem::create_directories(test_dir, ec);
        if (!ec)
        {
            std::filesystem::current_path(test_dir);
            // Isolate on-disk cache under test_dir (finding 10): cache_dir_for_key
            // honors XDG_CACHE_HOME, so redirect it away from the real user cache.
            setenv("XDG_CACHE_HOME", test_dir.c_str(), 1);
        }
    }

    void TearDown() override
    {
        std::filesystem::remove_all(test_dir);
    }

    std::filesystem::path test_dir;
    std::error_code ec;
};

TEST_F(CacheTest, ComputeCacheKeyDeterministic)
{
    std::vector<std::string> sources = {"test1.sv", "test2.sv"};

    // Create test source files
    std::ofstream out1("test1.sv");
    out1 << "module test1;\nendmodule\n";
    out1.close();

    std::ofstream out2("test2.sv");
    out2 << "module test2;\nendmodule\n";
    out2.close();

    std::ofstream cmake("CMakeLists.txt");
    cmake << "cmake_minimum_required(VERSION 3.22)\n";
    cmake.close();

    auto key1 = CacheBackend::compute_cache_key(sources, "CMakeLists.txt", "Release", "");
    auto key2 = CacheBackend::compute_cache_key(sources, "CMakeLists.txt", "Release", "");

    EXPECT_EQ(key1, key2);
}

TEST_F(CacheTest, ComputeCacheKeyDifferentForDifferentSources)
{
    std::vector<std::string> sources1 = {"test1.sv"};
    std::vector<std::string> sources2 = {"test2.sv"};

    std::ofstream out1("test1.sv");
    out1 << "module test1;\nendmodule\n";
    out1.close();

    std::ofstream out2("test2.sv");
    out2 << "module test2;\nendmodule\n";
    out2.close();

    std::ofstream cmake("CMakeLists.txt");
    cmake << "cmake_minimum_required(VERSION 3.22)\n";
    cmake.close();

    auto key1 = CacheBackend::compute_cache_key(sources1, "CMakeLists.txt", "Release", "");
    auto key2 = CacheBackend::compute_cache_key(sources2, "CMakeLists.txt", "Release", "");

    EXPECT_NE(key1, key2);
}

TEST_F(CacheTest, ComputeCacheKeyReturnsHex)
{
    std::vector<std::string> sources = {"test.sv"};

    std::ofstream out("test.sv");
    out << "module test;\nendmodule\n";
    out.close();

    std::ofstream cmake("CMakeLists.txt");
    cmake << "cmake_minimum_required(VERSION 3.22)\n";
    cmake.close();

    auto key = CacheBackend::compute_cache_key(sources, "CMakeLists.txt", "Release", "");

    // SHA-256 hex string should be 64 characters
    EXPECT_EQ(key.length(), 64u);

    // Should be valid hex
    for (char c : key)
    {
        EXPECT_TRUE((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'));
    }
}

TEST_F(CacheTest, ComputeCacheKeyAmbiguousConcatCollides)
{
    // Finding 5: unseparated concatenation of file contents is ambiguous.
    // "ab" + "c"  ==  "a" + "bc"  must NOT yield the same cache key.
    std::ofstream ab("ab.sv");
    ab << "ab";
    ab.close();
    std::ofstream c("c.sv");
    c << "c";
    c.close();
    std::ofstream a("a.sv");
    a << "a";
    a.close();
    std::ofstream bc("bc.sv");
    bc << "bc";
    bc.close();
    std::ofstream cmake("CMakeLists.txt");
    cmake << "cmake_minimum_required(VERSION 3.22)\n";
    cmake.close();

    std::vector<std::string> sources1 = {"ab.sv", "c.sv"};
    std::vector<std::string> sources2 = {"a.sv", "bc.sv"};

    auto key1 = CacheBackend::compute_cache_key(sources1, "CMakeLists.txt", "Release", "");
    auto key2 = CacheBackend::compute_cache_key(sources2, "CMakeLists.txt", "Release", "");

    EXPECT_NE(key1, key2);
}

TEST_F(CacheTest, ComputeCacheKeyFailsOnUnopenableFile)
{
    // Finding 5: an unopenable source must fail loudly, not be silently skipped
    // (a skipped file would produce a stale cache key for a partial build).
    std::vector<std::string> sources = {"does_not_exist.sv"};

    EXPECT_THROW(CacheBackend::compute_cache_key(sources, "CMakeLists.txt", "Release", ""),
                 std::runtime_error);
}

TEST_F(CacheTest, ComputeArtifactKeySeparatesOptLevels)
{
    // T-009 Phase 4: same sources, different opt levels must yield distinct
    // keys, so a cached .o/.ll never survives an --opt-level change.
    std::vector<std::string> sources = {"test.sv"};

    std::ofstream out("test.sv");
    out << "module test;\nendmodule\n";
    out.close();

    std::ofstream cmake("CMakeLists.txt");
    cmake << "cmake_minimum_required(VERSION 3.22)\n";
    cmake.close();

    auto key0 = CacheBackend::compute_artifact_key(
        sources, "CMakeLists.txt", "Release", "", "llvm", 0);
    auto key3 = CacheBackend::compute_artifact_key(
        sources, "CMakeLists.txt", "Release", "", "llvm", 3);

    EXPECT_NE(key0, key3);
}

TEST_F(CacheTest, ComputeArtifactKeySeparatesBackends)
{
    std::vector<std::string> sources = {"test.sv"};

    std::ofstream out("test.sv");
    out << "module test;\nendmodule\n";
    out.close();

    std::ofstream cmake("CMakeLists.txt");
    cmake << "cmake_minimum_required(VERSION 3.22)\n";
    cmake.close();

    auto keyA = CacheBackend::compute_artifact_key(
        sources, "CMakeLists.txt", "Release", "", "llvm", 1);
    auto keyB = CacheBackend::compute_artifact_key(
        sources, "CMakeLists.txt", "Release", "", "stub", 1);

    EXPECT_NE(keyA, keyB);
}

TEST_F(CacheTest, ComputeArtifactKeyDeterministic)
{
    std::vector<std::string> sources = {"test.sv"};

    std::ofstream out("test.sv");
    out << "module test;\nendmodule\n";
    out.close();

    std::ofstream cmake("CMakeLists.txt");
    cmake << "cmake_minimum_required(VERSION 3.22)\n";
    cmake.close();

    auto key1 = CacheBackend::compute_artifact_key(
        sources, "CMakeLists.txt", "Release", "", "llvm", 1);
    auto key2 = CacheBackend::compute_artifact_key(
        sources, "CMakeLists.txt", "Release", "", "llvm", 1);

    EXPECT_EQ(key1, key2);
    // Extends the T-008 key material, so it is a 64-char SHA-256 hex string.
    EXPECT_EQ(key1.length(), 64u);
    for (char c : key1)
    {
        EXPECT_TRUE((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'));
    }
}

TEST_F(CacheTest, CacheDirForKey)
{
    std::string sha = "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef";
    auto dir = CacheBackend::cache_dir_for_key(sha);

    // Path structure: ~/.cache/devsil/<sha>/
    // dir.filename() = hash, parent_path.filename() = "devsil"
    EXPECT_EQ(dir.filename(), sha);
    EXPECT_EQ(dir.parent_path().filename(), "devsil");
}

TEST_F(CacheTest, ExistsAndPutGetInvalidate)
{
#ifdef DEV_SIL_SMART_REBUILDS
    std::string sha = "aabbccddeeff00112233445566778899aabbccddeeff00112233445566778899";
    std::string target = "test_module";

    // Create a dummy artifact
    std::ofstream artifact("artifact.o");
    artifact << "dummy object file content";
    artifact.close();

    std::filesystem::path artifact_path = "artifact.o";

    // Initially should not exist
    EXPECT_FALSE(CacheBackend::exists(sha, target));

    // Put the artifact
    bool put_result = CacheBackend::put(sha, target, artifact_path);
    EXPECT_TRUE(put_result);

    // Now should exist
    EXPECT_TRUE(CacheBackend::exists(sha, target));

    // Get should return valid path
    auto cached_path = CacheBackend::get(sha, target);
    EXPECT_FALSE(cached_path.empty());
    EXPECT_TRUE(std::filesystem::exists(cached_path));

    // Invalidate
    CacheBackend::invalidate(sha, target);

    // Should no longer exist
    EXPECT_FALSE(CacheBackend::exists(sha, target));

    // Get should return empty path
    cached_path = CacheBackend::get(sha, target);
    EXPECT_TRUE(cached_path.empty());
#else
    GTEST_SKIP() << "DEV_SIL_SMART_REBUILDS not defined";
#endif
}

} // namespace devsil::compiler::test