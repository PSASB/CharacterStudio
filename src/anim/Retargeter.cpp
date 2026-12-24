#include "Retargeter.h"

#include <algorithm>
#include <cmath>

namespace cs {
namespace {

int MirrorJointIndex(int j) {
    switch (j) {
        case J_Clavicle_L: return J_Clavicle_R;
        case J_Clavicle_R: return J_Clavicle_L;
        case J_UpperArm_L: return J_UpperArm_R;
        case J_UpperArm_R: return J_UpperArm_L;
        case J_LowerArm_L: return J_LowerArm_R;
        case J_LowerArm_R: return J_LowerArm_L;
        case J_Hand_L:     return J_Hand_R;
        case J_Hand_R:     return J_Hand_L;
        case J_Thigh_L:    return J_Thigh_R;
        case J_Thigh_R:    return J_Thigh_L;
        case J_Calf_L:     return J_Calf_R;
        case J_Calf_R:     return J_Calf_L;
        case J_Foot_L:     return J_Foot_R;
        case J_Foot_R:     return J_Foot_L;
        case J_Toe_L:      return J_Toe_R;
        case J_Toe_R:      return J_Toe_L;
        default:           return j;
    }
}

} // namespace

Pose RetargetPoseByProportion(
    const Pose& srcPose,
    float srcHipHeight,
    float dstHipHeight,
    const std::array<Vec3, J_Count>& dstRestPos) {

    const float scale = (srcHipHeight > 1e-4f && std::isfinite(dstHipHeight))
        ? (dstHipHeight / srcHipHeight)
        : 1.0f;

    Pose dst{};
    dst.leftFootPlanted = srcPose.leftFootPlanted;
    dst.rightFootPlanted = srcPose.rightFootPlanted;
    dst.speedMps = srcPose.speedMps * scale;

    const auto& hier = GetSkeletonHierarchy();
    const Vec3 srcHips = srcPose.positions[J_Hips];
    dst.positions[J_Hips] = {srcHips.x * scale, srcHips.y * scale, srcHips.z * scale};

    // Hierarchy is strictly topological (parent < index), so a single pass propagates exact bone lengths.
    for (int j = 1; j < static_cast<int>(J_Count); ++j) {
        const size_t jIdx = static_cast<size_t>(j);
        const int parent = hier[jIdx].parent;
        const size_t pIdx = static_cast<size_t>(parent);

        const Vec3 srcBone = srcPose.positions[jIdx] - srcPose.positions[pIdx];
        const Vec3 dstRestBone = dstRestPos[jIdx] - dstRestPos[pIdx];
        const float srcLen = Length(srcBone);
        const float dstLen = Length(dstRestBone);

        if (srcLen > 1e-5f && dstLen > 1e-5f) {
            dst.positions[jIdx] = dst.positions[pIdx] + (srcBone / srcLen) * dstLen;
        } else {
            dst.positions[jIdx] = dst.positions[pIdx] + dstRestBone;
        }
    }

    // Preserve planted foot contact height against the destination ground clearance.
    const float desiredFootY = std::min(dstRestPos[J_Foot_L].y, dstRestPos[J_Foot_R].y);
    float shiftY = 0.0f;
    bool haveShift = false;
    if (dst.leftFootPlanted && dst.rightFootPlanted) {
        const float minPlantedY = std::min(dst.positions[J_Foot_L].y, dst.positions[J_Foot_R].y);
        shiftY = desiredFootY - minPlantedY;
        haveShift = true;
    } else if (dst.leftFootPlanted) {
        shiftY = desiredFootY - dst.positions[J_Foot_L].y;
        haveShift = true;
    } else if (dst.rightFootPlanted) {
        shiftY = desiredFootY - dst.positions[J_Foot_R].y;
        haveShift = true;
    }

    if (haveShift && std::isfinite(shiftY)) {
        for (auto& pos : dst.positions) {
            pos.y += shiftY;
        }
    }
    return dst;
}

void DetectFootContacts(
    AnimClip& clip,
    float heightThreshold,
    float velThreshold) {

    const size_t n = clip.frames.size();
    clip.leftContacts.assign(n, 0);
    clip.rightContacts.assign(n, 0);
    if (n == 0) {
        return;
    }

    const float fps = (std::isfinite(clip.fps) && clip.fps > 1e-3f) ? clip.fps : 30.0f;
    const float enterH = heightThreshold;
    const float exitH = heightThreshold * 1.25f;
    const float enterV = velThreshold;
    const float exitV = velThreshold * 1.35f;

    bool leftPlanted = false;
    bool rightPlanted = false;

    for (size_t i = 0; i < n; ++i) {
        const Vec3 lPos = clip.frames[i].positions[J_Foot_L];
        const Vec3 rPos = clip.frames[i].positions[J_Foot_R];

        float lSpeed = 0.0f;
        float rSpeed = 0.0f;
        if (n > 1) {
            const size_t prev = (i > 0) ? (i - 1) : 0;
            const size_t next = (i + 1 < n) ? (i + 1) : (n - 1);
            const float dt = static_cast<float>(next - prev) / fps;
            if (dt > 1e-6f) {
                lSpeed = Length(clip.frames[next].positions[J_Foot_L] - clip.frames[prev].positions[J_Foot_L]) / dt;
                rSpeed = Length(clip.frames[next].positions[J_Foot_R] - clip.frames[prev].positions[J_Foot_R]) / dt;
            }
        }

        if (!leftPlanted) {
            leftPlanted = (lPos.y <= enterH) && (lSpeed <= enterV);
        } else {
            leftPlanted = (lPos.y <= exitH) && (lSpeed <= exitV);
        }

        if (!rightPlanted) {
            rightPlanted = (rPos.y <= enterH) && (rSpeed <= enterV);
        } else {
            rightPlanted = (rPos.y <= exitH) && (rSpeed <= exitV);
        }

        clip.leftContacts[i] = leftPlanted ? 1u : 0u;
        clip.rightContacts[i] = rightPlanted ? 1u : 0u;
        clip.frames[i].leftFootPlanted = leftPlanted;
        clip.frames[i].rightFootPlanted = rightPlanted;
    }
}

void ExtractRootMotion(AnimClip& clip) {
    const size_t n = clip.frames.size();
    clip.rootVelocities.assign(n, Vec3{0.0f, 0.0f, 0.0f});
    if (n <= 1) {
        if (n == 1) {
            clip.frames[0].speedMps = 0.0f;
        }
        return;
    }

    const float fps = (std::isfinite(clip.fps) && clip.fps > 1e-3f) ? clip.fps : 30.0f;
    for (size_t i = 0; i < n; ++i) {
        const size_t prev = (i > 0) ? (i - 1) : 0;
        const size_t next = (i + 1 < n) ? (i + 1) : (n - 1);
        const float dt = static_cast<float>(next - prev) / fps;

        Vec3 vel{0.0f, 0.0f, 0.0f};
        if (dt > 1e-6f) {
            const Vec3 delta = clip.frames[next].positions[J_Hips] - clip.frames[prev].positions[J_Hips];
            vel = {delta.x / dt, 0.0f, delta.z / dt};
        }
        clip.rootVelocities[i] = vel;
        clip.frames[i].speedMps = Length(vel);
    }
}

AnimClip MirrorClip(const AnimClip& src) {
    AnimClip dst;
    dst.name = src.name.empty() ? "Clip_Mirror" : (src.name + "_Mirror");
    dst.fps = src.fps;
    dst.tag = src.tag;

    dst.frames.resize(src.frames.size());
    for (size_t f = 0; f < src.frames.size(); ++f) {
        const Pose& sp = src.frames[f];
        Pose dp{};
        dp.leftFootPlanted = sp.rightFootPlanted;
        dp.rightFootPlanted = sp.leftFootPlanted;
        dp.speedMps = sp.speedMps;

        for (int j = 0; j < static_cast<int>(J_Count); ++j) {
            const int mj = MirrorJointIndex(j);
            const Vec3 p = sp.positions[static_cast<size_t>(j)];
            dp.positions[static_cast<size_t>(mj)] = {-p.x, p.y, p.z};
        }
        dst.frames[f] = dp;
    }

    dst.leftContacts = src.rightContacts;
    dst.rightContacts = src.leftContacts;

    dst.rootVelocities.resize(src.rootVelocities.size());
    for (size_t i = 0; i < src.rootVelocities.size(); ++i) {
        const Vec3 v = src.rootVelocities[i];
        dst.rootVelocities[i] = {-v.x, v.y, v.z};
    }

    return dst;
}

} // namespace cs
