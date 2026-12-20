// T-012 Phase 1+2 — GTest for the constraint-aware random solver.
// Covers: domain clamping to width, determinism per seed, Impossible
// detection (empty domain), NoSolutionFound (contradictory relations),
// all six relation ops, and the rejection-budget path.

#include "../../src/sim/random_solver.h"
#include <gtest/gtest.h>
#include <algorithm>

using namespace devsil::sim;

TEST(RandomSolverTest, SimpleRangeSatisfied) {
    RandomSolver s(42);
    s.add_variable({"x", 8, 10, 20});
    auto r = s.generate();
    ASSERT_EQ(r.status, SolveStatus::Satisfied);
    EXPECT_GE(r.values.at("x"), 10u);
    EXPECT_LE(r.values.at("x"), 20u);
}

TEST(RandomSolverTest, DomainClampedToWidth) {
    // width 4: even if hi is huge, values must fit 4 bits
    RandomSolver s(7);
    s.add_variable({"x", 4, 0, 0xFFFFFFFFFFFFFFFFULL});
    auto r = s.generate();
    ASSERT_EQ(r.status, SolveStatus::Satisfied);
    EXPECT_LE(r.values.at("x"), 15u);
}

TEST(RandomSolverTest, DeterministicPerSeed) {
    auto run3 = [](uint64_t seed) {
        RandomSolver s(seed);
        s.add_variable({"x", 8, 0, 255});
        std::vector<uint64_t> out;
        for (int i = 0; i < 3; ++i) {
            auto r = s.generate();
            EXPECT_EQ(r.status, SolveStatus::Satisfied);
            out.push_back(r.values.at("x"));
        }
        return out;
    };
    EXPECT_EQ(run3(1234), run3(1234));
    // Different seeds almost surely differ over 3 draws of an 8-bit domain.
    EXPECT_NE(run3(1), run3(2));
}

TEST(RandomSolverTest, EmptyDomainIsImpossible) {
    RandomSolver s(1);
    s.add_variable({"x", 8, 30, 10});  // lo > hi
    auto r = s.generate();
    EXPECT_EQ(r.status, SolveStatus::Impossible);
}

TEST(RandomSolverTest, ContradictoryRelationsNoSolution) {
    // x < 2 && x > 5 over [0,15]: non-empty domain, unsatisfiable system.
    RandomSolver s(3);
    s.add_variable({"x", 4, 0, 15});
    s.add_relation({"x", "2", RelOp::Lt});
    s.add_relation({"x", "5", RelOp::Gt});
    auto r = s.generate();
    EXPECT_EQ(r.status, SolveStatus::NoSolutionFound);
}

TEST(RandomSolverTest, EqRelationCanSolve) {
    RandomSolver s(5);
    s.add_variable({"x", 8, 0, 255});
    s.add_relation({"x", "7", RelOp::Eq});
    auto r = s.generate();
    ASSERT_EQ(r.status, SolveStatus::Satisfied);
    EXPECT_EQ(r.values.at("x"), 7u);
}

TEST(RandomSolverTest, TwoVarRelationSatisfied) {
    RandomSolver s(9);
    s.add_variable({"a", 8, 0, 255});
    s.add_variable({"b", 8, 0, 255});
    s.add_relation({"a", "b", RelOp::Lt});   // a < b must hold
    bool any_a_nonzero = false;
    for (int i = 0; i < 50; ++i) {
        auto r = s.generate();
        ASSERT_EQ(r.status, SolveStatus::Satisfied);
        EXPECT_LT(r.values.at("a"), r.values.at("b"));
        if (r.values.at("a") != 0) any_a_nonzero = true;
    }
    EXPECT_TRUE(any_a_nonzero) << "a is stuck at 0 — solver not actually randomizing";
}

TEST(RandomSolverTest, AllSixRelationOpsHold) {
    struct Case { RelOp op; };
    const Case cases[] = {{RelOp::Lt}, {RelOp::Le}, {RelOp::Gt},
                          {RelOp::Ge}, {RelOp::Eq}, {RelOp::Ne}};
    auto holds = [](RelOp op, uint64_t a, uint64_t b) {
        switch (op) {
            case RelOp::Lt: return a < b;
            case RelOp::Le: return a <= b;
            case RelOp::Gt: return a > b;
            case RelOp::Ge: return a >= b;
            case RelOp::Eq: return a == b;
            case RelOp::Ne: return a != b;
        }
        return false;
    };
    for (int ci = 0; ci < 6; ++ci) {
        RandomSolver s(100 + ci);
        s.add_variable({"a", 8, 0, 255});
        s.add_variable({"b", 8, 0, 255});
        s.add_relation({"a", "b", cases[ci].op});
        for (int i = 0; i < 200; ++i) {
            auto r = s.generate();
            ASSERT_EQ(r.status, SolveStatus::Satisfied);
            ASSERT_TRUE(holds(cases[ci].op, r.values.at("a"), r.values.at("b")))
                << "relation violated at case " << ci;
        }
    }
}

TEST(RandomSolverTest, ZeroWidthVarIsImpossible) {
    RandomSolver s(2);
    s.add_variable({"x", 0, 0, 0});  // 0-bit: no representable values
    EXPECT_EQ(s.generate().status, SolveStatus::Impossible);
}
