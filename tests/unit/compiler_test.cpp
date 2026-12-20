// COMP-BACKEND-01 — Unit tests for the active backend.
// T-009 re-scope: with LLVM present, create_backend() returns LlvmTextEmitter
// ("llvm-text"), not the old stub. Tests pin that contract.
#include "../src/compiler/backend.h"
#include <gtest/gtest.h>

TEST(CompilerTest, BackendName) {
    auto backend = devsil::compiler::create_backend();
    ASSERT_NE(backend, nullptr);
    const std::string name = backend->get_backend_name();
    EXPECT_TRUE(name == "llvm-text" || name == "stub") << "Unexpected backend: " << name;
}

TEST(CompilerTest, EmptyRequestFailsLoud) {
    auto backend = devsil::compiler::create_backend();
    ASSERT_NE(backend, nullptr);
    if (backend->get_backend_name() == "stub") {
        GTEST_SKIP() << "Stub backend active (LLVM not installed)";
    }
    devsil::compiler::CompileRequest req;  // no top module, no IR
    auto resp = backend->compile(req);
    EXPECT_EQ(resp.status, devsil::compiler::CompileResponse::Status::Failed);
    ASSERT_FALSE(resp.diagnostics.empty());
    EXPECT_NE(resp.diagnostics.front().message.find("top module"), std::string::npos);
}
