// T-027 / T-028 / T-029 — SV OOP, Constrained-Random & UVM Phase Runtime impl

#include "sv_oop_runtime.h"

namespace devsil::runtime {

void SvClassRegistry::register_class(const std::string& name, const std::string& base_name) {
    if (name.empty()) return;
    classes_[name].base = base_name;
}

void SvClassRegistry::register_virtual_method(const std::string& class_name,
                                              const std::string& method_name,
                                              MethodFn fn) {
    classes_[class_name].vtable[method_name] = std::move(fn);
}

std::unique_ptr<SvObject> SvClassRegistry::create_object(const std::string& class_name) const {
    if (classes_.find(class_name) == classes_.end()) return nullptr;
    return std::make_unique<SvObject>(class_name);
}

bool SvClassRegistry::invoke_virtual(SvObject& obj,
                                     const std::string& method_name,
                                     uint64_t& out) const {
    std::string cur = obj.class_name();
    while (!cur.empty()) {
        auto cit = classes_.find(cur);
        if (cit == classes_.end()) break;
        auto mit = cit->second.vtable.find(method_name);
        if (mit != cit->second.vtable.end() && mit->second) {
            out = mit->second(obj);
            return true;
        }
        cur = cit->second.base;
    }
    return false;
}

bool SvClassRegistry::is_derived_from(const std::string& derived,
                                      const std::string& base) const {
    std::string cur = derived;
    while (!cur.empty()) {
        if (cur == base) return true;
        auto it = classes_.find(cur);
        if (it == classes_.end()) break;
        cur = it->second.base;
    }
    return false;
}

bool SvConstraintSolver::randomize(std::unordered_map<std::string, uint64_t>& out,
                                   uint32_t max_attempts) {
    if (specs_.empty()) return true;

    // Order variables honoring solve_before hints (stable fallback)
    std::vector<const SvConstraintSpec*> ordered;
    ordered.reserve(specs_.size());
    for (const auto& s : specs_) ordered.push_back(&s);

    for (const auto& [first, second] : order_) {
        auto it1 = std::find_if(ordered.begin(), ordered.end(),
                                [&](const SvConstraintSpec* s) { return s->name == first; });
        auto it2 = std::find_if(ordered.begin(), ordered.end(),
                                [&](const SvConstraintSpec* s) { return s->name == second; });
        if (it1 != ordered.end() && it2 != ordered.end() && it1 > it2) {
            std::iter_swap(it1, it2);
        }
    }

    for (uint32_t attempt = 0; attempt < max_attempts; ++attempt) {
        std::unordered_map<std::string, uint64_t> candidate;
        bool ok = true;

        for (const SvConstraintSpec* sp : ordered) {
            uint64_t v = 0;
            if (!sp->equal_to_var.empty()) {
                auto it = candidate.find(sp->equal_to_var);
                if (it == candidate.end()) { ok = false; break; }
                v = it->second;
            } else if (!sp->size_follows_var.empty()) {
                auto it = candidate.find(sp->size_follows_var);
                if (it == candidate.end()) { ok = false; break; }
                int64_t sz = static_cast<int64_t>(it->second) + sp->size_offset;
                if (sz < 0) { ok = false; break; }
                v = static_cast<uint64_t>(sz);
            } else if (!sp->inside_set.empty()) {
                std::uniform_int_distribution<size_t> dist(0, sp->inside_set.size() - 1);
                v = sp->inside_set[dist(rng_)];
            } else {
                uint64_t wmask = (sp->bit_width >= 64) ? ~0ULL : ((1ULL << sp->bit_width) - 1ULL);
                uint64_t lo = sp->min_val & wmask;
                uint64_t hi = std::min(sp->max_val, wmask);
                if (lo > hi) { ok = false; break; }
                std::uniform_int_distribution<uint64_t> dist(lo, hi);
                v = dist(rng_);
            }
            candidate[sp->name] = v;
        }

        if (!ok) continue;

        // Verify implication constraints
        for (const SvConstraintSpec* sp : ordered) {
            if (!sp->imply_cond_var.empty()) {
                auto cit = candidate.find(sp->imply_cond_var);
                if (cit != candidate.end() && cit->second != 0) {
                    if (candidate[sp->name] != sp->imply_val) {
                        ok = false;
                        break;
                    }
                }
            }
        }

        if (ok) {
            out = std::move(candidate);
            return true;
        }
    }
    return false;
}

std::vector<UvmPhaseKind> UvmPhaseRunner::run_test(const std::string& test_name) {
    active_test_ = test_name;
    static constexpr UvmPhaseKind kOrder[] = {
        UvmPhaseKind::Build,
        UvmPhaseKind::Connect,
        UvmPhaseKind::EndOfElaboration,
        UvmPhaseKind::StartOfSimulation,
        UvmPhaseKind::Run,
        UvmPhaseKind::Report
    };
    std::vector<UvmPhaseKind> executed;
    for (UvmPhaseKind phase : kOrder) {
        executed.push_back(phase);
        for (const auto& [name, hook] : components_) {
            (void)name;
            if (hook) hook(phase, config_db_);
        }
    }
    return executed;
}

}  // namespace devsil::runtime
