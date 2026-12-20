# Mission T-012 — Built-In Random Solver: Constraint-Aware Random Data Generation

Purpose: mission record per MISSION_TEMPLATE.md for T-012 (§15 of the EDA project document).

- **Objective:** Implement a built-in mathematical engine that generates random test data while respecting all design constraints, avoiding impossible combinations automatically.

- **Requirements (IDs):** HDL-006 (constant folding), EDA-001 (constraint solver)

- **Scope:**
  - Random number generation with constraint validation
  - Constraint definition via interface (ports, parameters)
  - Impossible combination detection
  - Integration with testbench $random replacement

- **Out of scope:**
  - Coverage-guided random generation
  - External solver integration (MiniSat, etc.)
  - Constraint file parsing (inline only)

- **Architecture constraints:**
  - Apache 2.0 license only
  - No GPL code
  - C++20, RAII, 4-space indent, Allman braces, 100 cols

- **Assigned workers:** sim-engineer (random engine), qa-regression-engineer (tests)

- **Task breakdown:**
  1. Implement constraint-aware random generator class
  2. Constraint specification via test interface
  3. Integration with simulation runtime
  4. Testbenches for random generation

- **File ownership:** `src/runtime/random_solver.h`, `src/sim/`, `tests/unit/`

- **Dependencies:** T-008 (cache for constraint definitions)

- **Implementation plan:**
  - **Phase 1:** Random generator class design
  - **Phase 2:** Constraint validation engine
  - **Phase 3:** Integration with testbench interface
  - **Phase 4:** Random generation tests

- **Test plan:**
  - `ctest` green: `random_solver_test`
  - Constraint satisfaction verification
  - No-impossible-combination detection test

- **Validation evidence:** 2026-12-13 — `./build/tests/random_solver_test` 9/9 PASSED (domain clamping, per-seed determinism, Impossible on empty domain, NoSolutionFound on contradictory system, all six relation ops over N=200 samples, budget path). Full `ctest` 19/19 PASSED (incl. new RandomSolver_TESTS; no regressions). CLI e2e: `DevSil tests/specimens/adder.sv --sim native --clock a --random-inputs a,b --seed 42` → Pass, random 8-bit values visible in VCD; determinism proven by identical VCD md5 across two same-seed runs, different md5 with seed 43. Fixed en route: unclosed `namespace devsil` in random_solver.h (broke all downstream std includes).

- **Independent review:** code-reviewer pass on random_solver.h

- **Integration:** integration-release-manager validates random generation in testbenches

- **Known limitations:** Simple constraint model; no SAT solver integration

- **Deliverables:** Random solver library; constraint-aware generators

- **Founder approval gate:** GATE 2 — **PROPOSED**

## Scope decision log

- Defer VHDL language support to separate milestone
- Defer functional coverage to T-011 milestone
- Source: _possible_features_list_ category "Mixing Languages & Models" → "Built-In Random Solver"