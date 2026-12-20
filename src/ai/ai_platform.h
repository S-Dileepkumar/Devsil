#pragma once
// AI-017..025 — Clean-room AI Verification Platform interfaces
// Multi-provider key metadata (never stores secrets in code), complexity-based
// model router, resource budget guard, and simulation-oracle RTL validation.

#include <cstdint>
#include <string>
#include <unordered_map>

namespace devsil::ai {

enum class TaskComplexity { Simple, Medium, Complex };

struct ProviderConfig {
    std::string name;         // e.g. "ollama-local", "openai-compat"
    std::string endpoint;     // e.g. "http://localhost:11434"
    bool uses_api_key = false;
    bool connected = false;
};

struct ResourceBudget {
    uint64_t max_vram_mb = 4096;
    uint64_t max_ram_mb = 4096;
    bool allow_background_training = false;
};

struct SimOracleValidation {
    std::string candidate_rtl_path;
    bool compiled = false;
    bool sim_passed = false;
    uint32_t diagnostics_count = 0;

    bool accepted() const noexcept { return compiled && sim_passed && diagnostics_count == 0; }
};

class AiPlatformRouter {
public:
    void register_provider(ProviderConfig cfg) {
        providers_[cfg.name] = std::move(cfg);
    }
    void set_budget(ResourceBudget b) noexcept { budget_ = b; }
    const ResourceBudget& budget() const noexcept { return budget_; }

    std::string route_model(TaskComplexity c) const {
        switch (c) {
            case TaskComplexity::Simple:  return "local-small";
            case TaskComplexity::Medium:  return "local-coder-7b";
            case TaskComplexity::Complex: return "hybrid-frontier";
        }
        return "local-small";
    }

    bool can_load_model(uint64_t required_vram_mb) const noexcept {
        return required_vram_mb <= budget_.max_vram_mb;
    }

private:
    std::unordered_map<std::string, ProviderConfig> providers_;
    ResourceBudget budget_;
};

}  // namespace devsil::ai
