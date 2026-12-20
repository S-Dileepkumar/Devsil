#pragma once
// src/ai/ai_engine.h — AI-016 Independent AI Engine (Ollama external-process boundary)
// Mirrors the Verilator external-process pattern: no in-process LLM linkage.

#include <string>
#include <unordered_map>
#include <vector>

namespace devsil {
namespace ai {

struct AiModelInfo {
    std::string name;
    std::string parameter_size;
    bool loaded = false;
};

struct AiInferenceRequest {
    std::string model;
    std::string prompt;
};

struct AiInferenceResponse {
    bool success = false;
    std::string output;
    std::string error_message;
};

class AiEngine {
public:
    static std::string detect_ollama_binary();

    bool register_model(const std::string& name, const std::string& parameter_size = "7B");
    bool load_model(const std::string& name);
    bool unload_model(const std::string& name);
    std::vector<AiModelInfo> list_models() const;

    AiInferenceResponse infer(const AiInferenceRequest& req) const;

private:
    std::unordered_map<std::string, AiModelInfo> registry_;
};

}  // namespace ai
}  // namespace devsil
