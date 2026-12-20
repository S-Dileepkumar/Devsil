#include "check.h"
#include "engine.h"
#include <cctype>
#include <unordered_map>
#include <unordered_set>
#include <string>

namespace devsil {
namespace engine {

// Duplicate signal names within a module
class DuplicateSignalCheck : public IAnalysisCheck {
public:
    const char* name() const override { return "duplicate-signal"; }
    void run(const ir::CompileUnit& unit, ir::AnalysisReport& report) override {
        for (const auto& [mname, mod] : unit.modules) {
            std::unordered_map<std::string, int> sig_count;
            for (const auto& s : mod.signals) sig_count[s.name]++;
            for (const auto& [n, c] : sig_count)
                if (c > 1) report.duplicate_signals++;
        }
    }
};

// Unbound instance ports + reference collection helper
class UnboundPortCheck : public IAnalysisCheck {
public:
    const char* name() const override { return "unbound-port"; }
    void run(const ir::CompileUnit& unit, ir::AnalysisReport& report) override {
        for (const auto& [mname, mod] : unit.modules)
            for (const auto& inst : mod.instances)
                for (const auto& [port, bind] : inst.port_bindings)
                    if (bind.empty()) report.unbound_instance_ports++;
    }
};

class OrphanSignalCheck : public IAnalysisCheck {
public:
    const char* name() const override { return "orphan-signal"; }
    void run(const ir::CompileUnit& unit, ir::AnalysisReport& report) override {
        auto is_ident_char = [](unsigned char c) { return std::isalnum(c) || c == '_'; };
        auto word_present = [&is_ident_char](const std::string& hay, const std::string& needle) {
            size_t pos = 0;
            while ((pos = hay.find(needle, pos)) != std::string::npos) {
                bool left_ok  = pos == 0 || !is_ident_char(hay[pos - 1]);
                size_t end = pos + needle.size();
                bool right_ok = end >= hay.size() || !is_ident_char(hay[end]);
                if (left_ok && right_ok) return true;
                pos = end;
            }
            return false;
        };
        for (const auto& [mname, mod] : unit.modules) {
            std::unordered_set<std::string> referenced;
            for (const auto& pb : mod.procedural_blocks)
                for (const auto& sig : pb.sensitivity_list) referenced.insert(sig);
            for (const auto& inst : mod.instances)
                for (const auto& [port, bind] : inst.port_bindings)
                    referenced.insert(bind);
            for (const auto& s : mod.signals)
                if (s.name.size() > 0)
                    for (const auto& pb : mod.procedural_blocks)
                        if (word_present(pb.body_ir, s.name)) referenced.insert(s.name);
            std::unordered_set<std::string> port_names;
            for (const auto& p : mod.ports) port_names.insert(p.name);
            for (const auto& s : mod.signals)
                if (port_names.count(s.name) == 0 && referenced.count(s.name) == 0)
                    report.orphan_signals.push_back(mname + "." + s.name);
        }
    }
};

// Factory producing a default-configured engine.
std::unique_ptr<AnalysisEngine> create_default_engine() {
    auto e = std::make_unique<AnalysisEngine>();
    e->register_check(std::make_unique<DuplicateSignalCheck>());
    e->register_check(std::make_unique<UnboundPortCheck>());
    e->register_check(std::make_unique<OrphanSignalCheck>());
    return e;
}

} // namespace engine
} // namespace devsil