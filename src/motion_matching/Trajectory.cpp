#include "Trajectory.h"

#include <cmath>

namespace cs {

std::array<TrajectorySample, 20> EvaluateTrajectoryArc(const StudioState& state) {
    std::array<TrajectorySample, 20> out{};
    for (size_t i = 0; i < out.size(); ++i) {
        const float s = static_cast<float>(i) / static_cast<float>(out.size() - 1);
        const float dx = state.steerX * s * s * 1.45f;
        const float dz = state.steerZ * s * 1.55f;
        out[i].desiredPos = {dx, 0.015f, dz};

        const float wobble = std::sin(s * 3.14159f + state.animTime * 1.8f) * 0.045f;
        out[i].matchedPos = {dx * 0.91f + wobble, 0.018f, dz * 0.96f};
    }
    return out;
}

MotionCostBreakdown EvaluateMotionCost(const StudioState& state) {
    MotionCostBreakdown b{};
    const float turn = std::abs(state.steerX);
    const float pulse = 0.5f + 0.5f * std::sin(state.animTime * 3.4f);

    b.poseCost = (0.28f + 0.16f * pulse) * state.weightFootPos;
    b.trajectoryCost = (0.18f + 0.25f * turn) * state.weightTrajPos;
    b.velocityCost = (0.12f + 0.10f * (1.0f - pulse)) * state.weightTrajDir;
    b.totalCost = b.poseCost + b.trajectoryCost + b.velocityCost;
    b.searchTimeMs = 0.14f + 0.07f * turn;

    if (std::abs(state.steerZ) < 0.25f) b.activeClip = "Idle_Loop";
    else if (state.steerX < -0.35f) b.activeClip = "Run_Turn_R45";
    else if (state.steerX > 0.35f) b.activeClip = "Run_Turn_L45";
    else b.activeClip = "Run_Fwd_Loop";

    b.activeFrame = static_cast<int>(std::fmod(state.animTime * 30.0f, 48.0f)) + 1;
    return b;
}

} // namespace cs
