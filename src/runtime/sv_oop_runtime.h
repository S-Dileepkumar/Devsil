#pragma once
// T-027 / T-028 / T-029 — SystemVerilog OOP, Constrained-Random & UVM Phase Runtime
// Clean-room Apache-2.0 C++20 runtime supporting IEEE 1800-2017 classes,
// inheritance, virtual dispatch, virtual interfaces, dynamic arrays, queues,
// mailbox/semaphore, constrained randomization, and UVM phase execution.

#include <algorithm>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <random>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace devsil::runtime {

// ---------------------------------------------------------------------------
// T-027: Dynamic arrays, queues, mailboxes, and semaphores
// ---------------------------------------------------------------------------
template <typename T>
using SvDynamicArray = std::vector<T>;

template <typename T>
class SvQueue {
public:
    void push_back(T v) { data_.push_back(std::move(v)); }
    void push_front(T v) { data_.push_front(std::move(v)); }
    bool pop_front(T& out) {
        if (data_.empty()) return false;
        out = std::move(data_.front());
        data_.pop_front();
        return true;
    }
    bool pop_back(T& out) {
        if (data_.empty()) return false;
        out = std::move(data_.back());
        data_.pop_back();
        return true;
    }
    size_t size() const noexcept { return data_.size(); }
    bool empty() const noexcept { return data_.empty(); }
    const T& at(size_t i) const { return data_.at(i); }

private:
    std::deque<T> data_;
};

template <typename T>
class SvMailbox {
public:
    explicit SvMailbox(size_t bound = 0) : bound_(bound) {}
    bool try_put(T item) {
        if (bound_ > 0 && q_.size() >= bound_) return false;
        q_.push_back(std::move(item));
        return true;
    }
    bool try_get(T& out) {
        if (q_.empty()) return false;
        out = std::move(q_.front());
        q_.pop_front();
        return true;
    }
    size_t num() const noexcept { return q_.size(); }

private:
    size_t bound_ = 0;  // 0 = unbounded
    std::deque<T> q_;
};

class SvSemaphore {
public:
    explicit SvSemaphore(int initial_keys = 0) : keys_(initial_keys) {}
    bool try_get(int count = 1) noexcept {
        if (count < 0 || keys_ < count) return false;
        keys_ -= count;
        return true;
    }
    void put(int count = 1) noexcept {
        if (count > 0) keys_ += count;
    }
    int available() const noexcept { return keys_; }

private:
    int keys_ = 0;
};

// ---------------------------------------------------------------------------
// T-027: SV Class instances, inheritance, virtual dispatch & virtual interface
// ---------------------------------------------------------------------------
class SvObject {
public:
    explicit SvObject(std::string class_name) : class_name_(std::move(class_name)) {}
    const std::string& class_name() const noexcept { return class_name_; }

    void set_field(const std::string& name, uint64_t val) { fields_[name] = val; }
    bool get_field(const std::string& name, uint64_t& out) const {
        auto it = fields_.find(name);
        if (it == fields_.end()) return false;
        out = it->second;
        return true;
    }
    const std::unordered_map<std::string, uint64_t>& fields() const noexcept { return fields_; }

private:
    std::string class_name_;
    std::unordered_map<std::string, uint64_t> fields_;
};

class SvClassRegistry {
public:
    using MethodFn = std::function<uint64_t(SvObject&)>;

    void register_class(const std::string& name, const std::string& base_name = "");
    void register_virtual_method(const std::string& class_name,
                                 const std::string& method_name,
                                 MethodFn fn);
    std::unique_ptr<SvObject> create_object(const std::string& class_name) const;
    bool invoke_virtual(SvObject& obj, const std::string& method_name, uint64_t& out) const;
    bool is_derived_from(const std::string& derived, const std::string& base) const;

private:
    struct ClassDesc {
        std::string base;
        std::unordered_map<std::string, MethodFn> vtable;
    };
    std::unordered_map<std::string, ClassDesc> classes_;
};

class SvVirtualInterface {
public:
    void bind_signal(const std::string& port, uint64_t* storage) {
        if (storage) signals_[port] = storage;
    }
    bool write(const std::string& port, uint64_t val) {
        auto it = signals_.find(port);
        if (it == signals_.end() || !it->second) return false;
        *(it->second) = val;
        return true;
    }
    bool read(const std::string& port, uint64_t& out) const {
        auto it = signals_.find(port);
        if (it == signals_.end() || !it->second) return false;
        out = *(it->second);
        return true;
    }

private:
    std::unordered_map<std::string, uint64_t*> signals_;
};

// ---------------------------------------------------------------------------
// T-028: Constrained-Random Solver (inside, ->, solve-before, array .size())
// ---------------------------------------------------------------------------
struct SvConstraintSpec {
    std::string name;
    int bit_width = 32;
    uint64_t min_val = 0;
    uint64_t max_val = 0xFFFFFFFFULL;
    std::vector<uint64_t> inside_set;  // if non-empty, value must be in set
    std::string equal_to_var;          // optional equality: var == equal_to_var
    std::string size_follows_var;      // optional array len: var == other + 1
    int size_offset = 0;
    std::string imply_cond_var;        // optional implication: (cond != 0) -> (var == imply_val)
    uint64_t imply_val = 0;
};

class SvConstraintSolver {
public:
    explicit SvConstraintSolver(uint64_t seed = 1) : rng_(seed) {}

    void add_var(SvConstraintSpec spec) { specs_.push_back(std::move(spec)); }
    void solve_before(std::string first, std::string second) {
        order_.emplace_back(std::move(first), std::move(second));
    }

    bool randomize(std::unordered_map<std::string, uint64_t>& out,
                   uint32_t max_attempts = 1024);

private:
    std::mt19937_64 rng_;
    std::vector<SvConstraintSpec> specs_;
    std::vector<std::pair<std::string, std::string>> order_;
};

// ---------------------------------------------------------------------------
// T-029: UVM Config DB & Phase Runner (build -> connect -> eoe -> sos -> run -> report)
// ---------------------------------------------------------------------------
enum class UvmPhaseKind {
    Build,
    Connect,
    EndOfElaboration,
    StartOfSimulation,
    Run,
    Report
};

class UvmConfigDb {
public:
    void set(const std::string& scope, const std::string& field, uint64_t value) {
        db_[scope + "::" + field] = value;
    }
    bool get(const std::string& scope, const std::string& field, uint64_t& out) const {
        auto it = db_.find(scope + "::" + field);
        if (it != db_.end()) {
            out = it->second;
            return true;
        }
        auto wild = db_.find("*::" + field);
        if (wild != db_.end()) {
            out = wild->second;
            return true;
        }
        return false;
    }

private:
    std::unordered_map<std::string, uint64_t> db_;
};

class UvmPhaseRunner {
public:
    using PhaseHook = std::function<void(UvmPhaseKind, UvmConfigDb&)>;

    void register_component(std::string name, PhaseHook hook) {
        components_.emplace_back(std::move(name), std::move(hook));
    }
    UvmConfigDb& config_db() noexcept { return config_db_; }
    std::vector<UvmPhaseKind> run_test(const std::string& test_name);

    const std::string& active_test() const noexcept { return active_test_; }

private:
    UvmConfigDb config_db_;
    std::string active_test_;
    std::vector<std::pair<std::string, PhaseHook>> components_;
};

}  // namespace devsil::runtime
