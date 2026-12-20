// src/ai/ai_engine.cc — AI-016 Independent AI Engine implementation

#include "ai_engine.h"

#include <cstdio>
#include <cstdlib>
#include <sstream>
#include <sys/wait.h>
#include <unistd.h>

namespace devsil {
namespace ai {

std::string AiEngine::detect_ollama_binary() {
    const char* env_bin = std::getenv("OLLAMA_BIN");
    if (env_bin && *env_bin) {
        return std::string(env_bin);
    }
    FILE* fp = popen("which ollama 2>/dev/null", "r");
    if (!fp) return "";
    char buf[512];
    std::string path;
    if (fgets(buf, sizeof(buf), fp)) {
        path = buf;
        while (!path.empty() && (path.back() == '\n' || path.back() == '\r')) {
            path.pop_back();
        }
    }
    pclose(fp);
    return path;
}

bool AiEngine::register_model(const std::string& name, const std::string& parameter_size) {
    if (name.empty()) return false;
    registry_[name] = AiModelInfo{name, parameter_size, false};
    return true;
}

bool AiEngine::load_model(const std::string& name) {
    auto it = registry_.find(name);
    if (it == registry_.end()) return false;
    it->second.loaded = true;
    return true;
}

bool AiEngine::unload_model(const std::string& name) {
    auto it = registry_.find(name);
    if (it == registry_.end()) return false;
    it->second.loaded = false;
    return true;
}

std::vector<AiModelInfo> AiEngine::list_models() const {
    std::vector<AiModelInfo> out;
    out.reserve(registry_.size());
    for (const auto& kv : registry_) {
        out.push_back(kv.second);
    }
    return out;
}

AiInferenceResponse AiEngine::infer(const AiInferenceRequest& req) const {
    AiInferenceResponse resp;
    auto it = registry_.find(req.model);
    if (it == registry_.end() || !it->second.loaded) {
        resp.error_message = "Model not registered or not loaded: " + req.model;
        return resp;
    }

    const std::string bin = detect_ollama_binary();
    if (bin.empty()) {
        resp.error_message = "Ollama external binary not found (set OLLAMA_BIN or install ollama)";
        return resp;
    }

    int pipefd[2];
    if (pipe(pipefd) != 0) {
        resp.error_message = "Failed to create pipe for ollama invocation";
        return resp;
    }

    pid_t pid = fork();
    if (pid < 0) {
        close(pipefd[0]);
        close(pipefd[1]);
        resp.error_message = "Failed to fork ollama process";
        return resp;
    }

    if (pid == 0) {
        close(pipefd[0]);
        dup2(pipefd[1], STDOUT_FILENO);
        dup2(pipefd[1], STDERR_FILENO);
        close(pipefd[1]);
        char* const argv[] = {
            const_cast<char*>(bin.c_str()),
            const_cast<char*>("run"),
            const_cast<char*>(req.model.c_str()),
            const_cast<char*>(req.prompt.c_str()),
            nullptr
        };
        execvp(bin.c_str(), argv);
        _exit(127);
    }

    close(pipefd[1]);
    std::ostringstream oss;
    char buf[512];
    ssize_t n = 0;
    while ((n = read(pipefd[0], buf, sizeof(buf))) > 0) {
        oss.write(buf, n);
    }
    close(pipefd[0]);

    int status = 0;
    waitpid(pid, &status, 0);
    resp.output = oss.str();
    resp.success = (WIFEXITED(status) && WEXITSTATUS(status) == 0);
    if (!resp.success) {
        resp.error_message = "Ollama exited with non-zero status";
    }
    return resp;
}

}  // namespace ai
}  // namespace devsil
