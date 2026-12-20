// AI-016 — Independent AI Engine tests (model registry + external Ollama boundary)

#include <gtest/gtest.h>
#include "ai/ai_engine.h"

using namespace devsil::ai;

TEST(AiEngineTest, ModelRegistryLifecycle) {
    AiEngine engine;
    EXPECT_TRUE(engine.register_model("qwen2.5-coder:7b", "7B"));
    EXPECT_FALSE(engine.register_model(""));

    auto models = engine.list_models();
    ASSERT_EQ(models.size(), 1u);
    EXPECT_FALSE(models[0].loaded);

    EXPECT_TRUE(engine.load_model("qwen2.5-coder:7b"));
    EXPECT_TRUE(engine.list_models()[0].loaded);

    EXPECT_TRUE(engine.unload_model("qwen2.5-coder:7b"));
    EXPECT_FALSE(engine.list_models()[0].loaded);
}

TEST(AiEngineTest, InferFailsLoudWhenUnloadedOrOllamaMissing) {
    AiEngine engine;
    auto r1 = engine.infer({"missing_model", "hello"});
    EXPECT_FALSE(r1.success);
    EXPECT_NE(r1.error_message.find("not registered"), std::string::npos);

    ASSERT_TRUE(engine.register_model("test-model", "3B"));
    ASSERT_TRUE(engine.load_model("test-model"));
    if (AiEngine::detect_ollama_binary().empty()) {
        auto r2 = engine.infer({"test-model", "hello"});
        EXPECT_FALSE(r2.success);
        EXPECT_NE(r2.error_message.find("Ollama external binary not found"), std::string::npos);
    }
}
