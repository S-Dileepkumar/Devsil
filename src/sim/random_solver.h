#pragma once
// T-012 Random Solver (EDA-001): interval domains + rejection sampling.
// Deterministic per seed (std::mt19937_64). No SAT solver (mission rule).
// Design note: eda-platform/docs/design-notes/2026-12-13-t012-random-solver.md

#include <cstdint>
#include <random>
#include <string>
#include <unordered_map>
#include <vector>

namespace devsil {
namespace sim {

struct RandVar {
    std::string name;
    int width = 1;
    uint64_t lo = 0;
    uint64_t hi = 0;  // 0 = full width domain [0, 2^width-1]
};

enum class RelOp { Lt, Le, Gt, Ge, Eq, Ne };

struct RandRelation {
    std::string lhs;
    std::string rhs;
    RelOp op = RelOp::Lt;
};

enum class SolveStatus { Satisfied, Impossible, NoSolutionFound };

struct SolveResult {
    SolveStatus status = SolveStatus::NoSolutionFound;
    std::unordered_map<std::string, uint64_t> values;
};

class RandomSolver {
public:
    explicit RandomSolver(uint64_t seed = 0);

    RandomSolver(const RandomSolver&) = delete;
    RandomSolver& operator=(const RandomSolver&) = delete;
    RandomSolver(RandomSolver&&) = default;
    RandomSolver& operator=(RandomSolver&&) = default;

    void add_variable(RandVar v);
    void add_relation(RandRelation r);
    SolveResult generate();

private:
    std::vector<RandVar> vars_;
    std::vector<RandRelation> rels_;
    std::mt19937_64 rng_;
    static constexpr uint32_t kRejectionBudget = 1024;
};

}  // namespace sim
}  // namespace devsil
