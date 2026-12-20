# T-012 Design Note — Constraint-Aware Random Solver

Date: 2026-12-13 · Mission: T-012 · Owner: sim-engineer role

## Problem

Generate random test data for simulation inputs while respecting simple
constraints, detecting impossible combinations before sampling. The mission
(T-012) forbids SAT solver integration and constraint-file parsing; the
constraint model is inline (API-level).

Reuse gate (invent-technique), one line per option:
1. **In codebase?** No — grep for mt19937/random_solver/constraint is clean;
   `SimConfig::random_seed`/`init_value` are dead knobs never consumed.
2. **In std::?** The *generation* layer uses `std::mt19937_64` + uniform
   distributions (std covers it). Only the thin constraint layer is invented.
3. **Named DSA?** Interval domains + rejection sampling is the canonical
   non-SAT approach for simple relational constraints; used as-is.
4. **GPL-free in-tree?** None (Slang/LLVM are frontends/backends, not solvers).

## Invariants

- A `ConstraintSet` holds variables with interval domains `[lo, hi]` clamped
  to their port widths, and binary relations (`< <= > >= == !=`).
- `RandomSolver::generate()` returns exactly one of:
  - `Satisfied` — every relation holds for the returned values;
  - `Impossible` — some domain is empty (detected up front, before sampling);
  - `NoSolutionFound` — the rejection budget was exhausted (unsatisfiable or
    too tight; distinct from Impossible so callers can distinguish
    "proven impossible" from "gave up").
- Same seed ⇒ same value sequence (determinism for regression repro).
- Domain bounds are masked to the variable's declared width (no out-of-width
  values can be produced).

## Complexity

- Domain check: O(V + R) per generate call (V vars, R relations).
- Rejection sampling: worst case O(B·(V + R)) with budget B (default 1024);
  expected O(V + R) for loose constraints. For tight/no-solution systems this
  degrades linearly in the budget — the next step up would be arc-consistency
  propagation (bounds narrowing before sampling), noted as the upgrade point.
- Space: O(V + R).

## Interface sketch

```cpp
namespace devsil::sim {

struct RandVar {                 // one constrained variable
    std::string name;
    int width;                   // bits; domain is clamped to width
    uint64_t lo = 0, hi;         // hi defaults to width mask
};

enum class RelOp { Lt, Le, Gt, Ge, Eq, Ne };
struct RandRelation { std::string lhs, rhs; RelOp op; };

enum class SolveStatus { Satisfied, Impossible, NoSolutionFound };
struct SolveResult {
    SolveStatus status;
    std::unordered_map<std::string, uint64_t> values;  // valid iff Satisfied
};

class RandomSolver {
public:
    explicit RandomSolver(uint64_t seed = 0);
    void add_variable(RandVar v);
    void add_relation(RandRelation r);
    SolveResult generate();          // one sample; solver is reusable
};

}  // namespace devsil::sim
```

Engine integration (additive to SimConfig): `random_inputs` (names of top
input ports to drive randomly), consumed by NativeSimEngine at each auto-clock
posedge; CLI `--random-inputs a,b --seed N`.

## Evidence plan

- `tests/unit/random_solver_test.cpp`: domain clamping to width; determinism
  (same seed ⇒ same sequence); Impossible detection (empty domain, and
  contradictory `x < 2 && x > 5` tight-system → NoSolutionFound); all six
  relation ops hold on generated samples (property loop, N=200); budget
  exhaustion path.
- `tests/unit/random_stimulus_test.cpp`: engine e2e — with `random_inputs`
  set, a driven input changes over time and stays within its width; with it
  unset, behavior is unchanged (no regression).
- Full ctest green.
