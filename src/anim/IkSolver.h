#pragma once

#include "../core/Math.h"
#include "../rig/Skeleton.h"

namespace cs {

void SolveTwoBoneIK(
    const Vec3& root,
    const Vec3& mid,
    const Vec3& end,
    const Vec3& target,
    const Vec3& poleHint,
    Vec3& outMid,
    Vec3& outEnd);

void ApplyFootGroundLock(
    Pose& pose,
    float groundY = 0.0f,
    float footHeightOffset = 0.07f);

void ApplyLookAtAimIK(
    Pose& pose,
    const Vec3& targetWorld,
    float weight = 0.65f);

} // namespace cs
