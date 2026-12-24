#pragma once

#include "../core/Math.h"
#include "../rig/Skeleton.h"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace cs {

struct AnimClip {
    std::string name;
    float fps = 30.0f;
    std::vector<Pose> frames;
    std::vector<uint8_t> leftContacts;
    std::vector<uint8_t> rightContacts;
    std::vector<Vec3> rootVelocities;
    std::string tag;
};

Pose RetargetPoseByProportion(
    const Pose& srcPose,
    float srcHipHeight,
    float dstHipHeight,
    const std::array<Vec3, J_Count>& dstRestPos);

void DetectFootContacts(
    AnimClip& clip,
    float heightThreshold = 0.11f,
    float velThreshold = 0.65f);

void ExtractRootMotion(AnimClip& clip);

AnimClip MirrorClip(const AnimClip& src);

} // namespace cs
