// HDL-FRONTEND-01 — Unit tests for frontend adapter (stub or real slang)
#include "../src/frontend/adapter.h"
#include <gtest/gtest.h>

namespace {
using devsil::frontend::create_adapter;
}

TEST(FrontendTest, AdapterReturnsVersion) {
    auto adapter = create_adapter();
    ASSERT_NE(adapter, nullptr);
    // "stub" when Slang not linked; "slang-real" when linked.
    // Assert non-empty so both builds pass.
    EXPECT_FALSE(adapter->get_version().empty());
}

TEST(FrontendTest, ParseNonexistentSource) {
    auto adapter = create_adapter();
    auto result = adapter->parse({"nonexistent.sv"});
    EXPECT_TRUE(result.modules.empty());
}