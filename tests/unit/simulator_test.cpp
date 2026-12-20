// SIM-RUNTIME-01 — Unit tests for simulation engine stub
#include "../src/runtime/engine.h"
#include <gtest/gtest.h>

TEST(SimulatorTest, PassesWithDefaults) {
    auto sim = devsil::runtime::create_simulator();
    ASSERT_NE(sim, nullptr);
    devsil::runtime::SimConfig config;
    config.sim_duration_ns = 1000;
    auto result = sim->run(config);
    EXPECT_EQ(result.status, devsil::runtime::SimResult::Status::Pass);
    EXPECT_EQ(result.final_time_ns, config.sim_duration_ns);
}

TEST(SimulatorTest, ConfigurableDuration) {
    auto sim = devsil::runtime::create_simulator();
    ASSERT_NE(sim, nullptr);
    devsil::runtime::SimConfig config;
    config.sim_duration_ns = 500;
    auto result = sim->run(config);
    EXPECT_EQ(result.final_time_ns, 500);
}