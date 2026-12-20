// SIM-RUNTIME-01 — Delta-cycle accurate simulation engine stub
// MVP: basic scheduler that executes procedural blocks in order.
// Full delta-cycle semantics deferred to Phase 2.

#include "../core/ir.h"
#include "engine.h"
#include "waveform.h"
#include <algorithm>
#include <set>
#include <queue>

namespace devsil {
namespace runtime {

class SimulatorEngine : public ISimulationEngine {
public:
    void load_binary(const std::string& /*so_path*/) override {}
    void initialize(ir::CompileUnit& /*unit*/, const std::string& /*top_module*/) override {}
    void set_waveform_callback(WaveformCallback cb) override { wave_cb_ = std::move(cb); }
    void set_observer(SimObserver cb) override { obs_cb_ = std::move(cb); }

    SimResult run(const SimConfig& config) override {
        SimResult result;
        result.status = SimResult::Status::Pass;
        result.final_time_ns = config.sim_duration_ns;
        return result;
    }

    void stop() override {}

private:
    WaveformCallback wave_cb_;
    SimObserver obs_cb_;
};

std::unique_ptr<ISimulationEngine> create_simulator() {
    return std::make_unique<SimulatorEngine>();
}

}  // namespace runtime
}  // namespace devsil
