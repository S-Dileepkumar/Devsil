// T-012 Random Solver (EDA-001): interval domains + rejection sampling.
// Deterministic per seed (std::mt19937_64). No SAT solver (mission rule).
//
// Semantics:
//  - Impossible: a raw domain is empty before any sampling (width 0 or lo>hi).
//  - NoSolutionFound: sampling repaired/checked every relation but the
//    rejection budget was exhausted (unsatisfiable or too tight).
//  - Satisfied: returned values hold every relation; pinned Eq values
//    (x == literal) are applied before sampling, and variable==variable
//    equalities are repaired post-sample so wide-domain Eq is not a
//    budget lottery.
//
// Called by: tests/unit/random_solver_test.cpp; NativeSimEngine (T-012 P3).
// Design note: eda-platform/docs/design-notes/2026-12-13-t012-random-solver.md

#include "sim/random_solver.h"

#include <limits>
#include <algorithm>

namespace devsil {
namespace sim {

RandomSolver::RandomSolver(uint64_t seed) : rng_(seed)
{
}

void RandomSolver::add_variable(RandVar v)
{
    // Clamp the domain to the declared width so no out-of-width value can
    // ever be produced (hi == 0 is the documented "full width" default).
    if (v.width > 0 && v.width <= 64)
    {
        const uint64_t mask = (v.width == 64) ? ~0ULL : ((1ULL << v.width) - 1);
        v.lo &= mask;
        v.hi = (v.hi == 0) ? mask : (v.hi & mask);
    }
    vars_.push_back(std::move(v));
}

void RandomSolver::add_relation(RandRelation r)
{
    rels_.push_back(std::move(r));
}

namespace
{

// Parse "2", "255", ... as an unsigned literal. False on non-numeric or
// out-of-range input.
bool parse_literal(const std::string& name, uint64_t& out)
{
    try
    {
        size_t pos = 0;
        out = std::stoull(name, &pos);
        return pos == name.size() && !name.empty();
    }
    catch (...)
    {
        return false;
    }
}

bool holds(RelOp op, uint64_t a, uint64_t b)
{
    switch (op)
    {
        case RelOp::Lt:
            return a < b;
        case RelOp::Le:
            return a <= b;
        case RelOp::Gt:
            return a > b;
        case RelOp::Ge:
            return a >= b;
        case RelOp::Eq:
            return a == b;
        case RelOp::Ne:
            return a != b;
    }
    return false;
}

}  // namespace

SolveResult RandomSolver::generate()
{
    // 1. Proven-impossible, before any sampling.
    for (const auto& v : vars_)
    {
        if (v.width <= 0 || v.lo > v.hi)
            return {SolveStatus::Impossible, {}};
    }

    // 2. Exact pins from `x == literal` relations. A conflicting or
    //    out-of-domain pin can never be satisfied -- give up up front.
    std::unordered_map<std::string, uint64_t> pinned;
    bool unsatisfiable = false;
    for (const auto& rel : rels_)
    {
        if (rel.op != RelOp::Eq)
            continue;
        const bool l_var = std::find_if(vars_.begin(), vars_.end(),
            [&](const RandVar& v) { return v.name == rel.lhs; }) != vars_.end();
        const bool r_var = std::find_if(vars_.begin(), vars_.end(),
            [&](const RandVar& v) { return v.name == rel.rhs; }) != vars_.end();
        uint64_t l_lit = 0, r_lit = 0;
        const bool l_lit_ok = parse_literal(rel.lhs, l_lit);
        const bool r_lit_ok = parse_literal(rel.rhs, r_lit);

        if (l_var && r_var)
            continue;  // repaired post-sample; both sides sampled
        if (!l_var && !r_var)
        {
            if (l_lit_ok && r_lit_ok && l_lit != r_lit)
                unsatisfiable = true;  // 1 == 2
            continue;
        }
        const std::string& vname = l_var ? rel.lhs : rel.rhs;
        const uint64_t val = l_var ? r_lit : l_lit;
        if (!unsatisfiable)
        {
            const auto it = pinned.find(vname);
            if (it != pinned.end() && it->second != val)
                unsatisfiable = true;
            else
            {
                pinned[vname] = val;
                const auto& dv = std::find_if(vars_.begin(), vars_.end(),
                    [&](const RandVar& v) { return v.name == vname; }) == vars_.end()
                    ? vars_.front()  // unknown name: sampling rejects it
                    : *std::find_if(vars_.begin(), vars_.end(),
                        [&](const RandVar& v) { return v.name == vname; });
                if (val < dv.lo || val > dv.hi)
                    unsatisfiable = true;
            }
        }
    }
    if (unsatisfiable)
        return {SolveStatus::NoSolutionFound, {}};

    // 3. Rejection sampling over the free variables.
    for (uint32_t attempt = 0; attempt < kRejectionBudget; ++attempt)
    {
        std::unordered_map<std::string, uint64_t> values(pinned);
        bool ok = true;

        for (const auto& v : vars_)
        {
            if (values.find(v.name) != values.end())
                continue;  // pinned
            std::uniform_int_distribution<uint64_t> dist(v.lo, v.hi);
            values[v.name] = dist(rng_);
        }

        // Repair variable==variable equalities so a wide-domain Eq does
        // not depend on the budget hitting two matching draws.
        for (const auto& rel : rels_)
        {
            if (rel.op != RelOp::Eq)
                continue;
            const auto l = values.find(rel.lhs);
            const auto r = values.find(rel.rhs);
            if (l != values.end() && r != values.end() && l->second != r->second)
                l->second = r->second;
        }

        for (const auto& rel : rels_)
        {
            uint64_t l = 0, r = 0;
            const auto lv = values.find(rel.lhs);
            const auto rv = values.find(rel.rhs);
            const bool l_known = (lv != values.end()) || parse_literal(rel.lhs, l);
            const bool r_known = (rv != values.end()) || parse_literal(rel.rhs, r);
            if (l_known)
                l = (lv != values.end()) ? lv->second : l;
            if (r_known)
                r = (rv != values.end()) ? rv->second : r;
            if (!l_known || !r_known || !holds(rel.op, l, r))
            {
                ok = false;
                break;
            }
        }

        if (ok)
            return {SolveStatus::Satisfied, std::move(values)};
    }

    return {SolveStatus::NoSolutionFound, {}};
}

}  // namespace sim
}  // namespace devsil
