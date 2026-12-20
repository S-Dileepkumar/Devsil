//------------------------------------------------------------------------------
// auto_clock_driver.h - Synthetic clock stimulus for testbench-less specimens
// T-P0: Auto-clock generator when clock_port is set but no external driver found.
//
// Design: Simple toggle-based driver that produces a square wave.
// Period defaults to sim_duration_ns / 10 (minimum 1 ns per edge).
// Gate: DEV_SIL_AUTO_CLOCK CMake define (off by default).
//------------------------------------------------------------------------------
#pragma once

#include <cstdint>
#include <functional>
#include <string>

namespace devsil::runtime {

/// AutoClockDriver generates synthetic clock transitions for testbench-less specimens.
/// Injects posedge/negedge events into the native engine's event queue at regular intervals.
class AutoClockDriver {
public:
    AutoClockDriver() = default;
    ~AutoClockDriver() = default;

    /// Configure the driver with clock port name and simulation parameters.
    /// @param clock_port_name Fully qualified clock signal name (e.g., "top.clk")
    /// @param period_ns Clock period in nanoseconds (must be >= 2 for full cycle)
    /// @param sim_duration_ns Total simulation duration (driver stops after this)
    void configure(const std::string& clock_port_name, uint64_t period_ns, uint64_t sim_duration_ns) {
        clock_port_ = clock_port_name;
        period_ns_ = period_ns;
        sim_duration_ns_ = sim_duration_ns;
        current_time_ = 0;
        next_edge_time_ = 0;
        current_value_ = 0;
    }

    /// Check if this driver is active.
    [[nodiscard]] bool is_active() const noexcept {
        return !clock_port_.empty();
    }

    /// Get the clock port name this driver is toggling.
    [[nodiscard]] const std::string& clock_port() const noexcept { return clock_port_; }

    /// Process the auto-clock for one delta cycle.
    /// Returns pair: (event_handler, should_continue) or (nullptr, false) if done.
    /// The event_handler, when invoked, toggles the clock and schedules the next edge.
    using EventHandler = std::function<void()>;

    /// Advance the clock generator and return an event to fire at the next edge.
    /// Returns (handler, continue) where handler toggles clock and schedules next edge.
    /// Returns (nullptr, false) when simulation duration exceeded.
    std::pair<EventHandler, bool> tick() {
        if (!is_active() || current_time_ > sim_duration_ns_) {
            return {nullptr, false};
        }

        // Schedule next edge
        uint64_t edge_time = next_edge_time_;
        uint64_t new_value = 1 - current_value_;  // toggle

        // Advance to next edge time (half period)
        next_edge_time_ += period_ns_ / 2;
        current_time_ = edge_time;

        if (edge_time > sim_duration_ns_) {
            return {nullptr, false};
        }

        current_value_ = new_value;

        // Capture by value for the event
        std::string port = clock_port_;
        return {
            [this, port, new_val = new_value, edge = edge_time]() {
                // This would be called by the engine - for now we just track state
                // The actual signal application happens via the engine's apply_signal_value
                // This is a placeholder - the real integration is in native_engine.cc
            },
            edge_time <= sim_duration_ns_
        };
    }

    /// Get current clock value (for signal application).
    [[nodiscard]] uint64_t current_value() const noexcept { return current_value_; }

    /// Reset to initial state (clock = 0, ready for new simulation).
    void reset() {
        current_time_ = 0;
        next_edge_time_ = 0;
        current_value_ = 0;
    }

private:
    std::string clock_port_;
    uint64_t period_ns_ = 10;       /// Clock period (default 10ns)
    uint64_t sim_duration_ns_ = 1000; /// Total simulation duration
    uint64_t current_time_ = 0;     /// Current simulated time
    uint64_t next_edge_time_ = 1;   /// Time of next clock edge (start at 1 for posedge)
    uint64_t current_value_ = 0;    /// Current clock value (0 or 1)
};

} // namespace devsil::runtime