#pragma once

#include "../core/Math.h"
#include "../core/Types.h"

#include <array>

namespace cs {

struct TrajectorySample {
    Vec3 desiredPos;
    Vec3 matchedPos;
};

struct MotionCostBreakdown {
    float poseCost = 0.0f;
    float trajectoryCost = 0.0f;
    float velocityCost = 0.0f;
    float totalCost = 0.0f;
    float searchTimeMs = 0.16f;
    const char* activeClip = "Run_Turn_L45";
    int activeFrame = 18;
};

std::array<TrajectorySample, 20> EvaluateTrajectoryArc(const StudioState& state);
MotionCostBreakdown EvaluateMotionCost(const StudioState& state);

} // namespace cs
