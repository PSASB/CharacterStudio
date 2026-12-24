#include "IkSolver.h"
#include "../rig/AutoRigger.h"

#include <algorithm>
#include <cmath>

namespace cs {
namespace {

constexpr float kPi = 3.14159265358979323846f;

void LockLegToGround(
    Pose& pose,
    JointId thighId,
    JointId calfId,
    JointId footId,
    JointId toeId,
    bool planted,
    float groundY,
    float footHeightOffset) {

    const Vec3 thigh = pose.positions[thighId];
    const Vec3 knee = pose.positions[calfId];
    const Vec3 foot = pose.positions[footId];
    const Vec3 toe = pose.positions[toeId];

    const float targetY = groundY + footHeightOffset;
    const bool needsLock = planted || (foot.y < targetY);
    if (!needsLock) {
        return;
    }

    const Vec3 target{foot.x, targetY, foot.z};
    // Keep knee pole slightly ahead of the thigh-to-foot line to prevent popping or flipping.
    const Vec3 poleHint{knee.x, std::max(knee.y, (thigh.y + targetY) * 0.5f), std::max(knee.z, foot.z + 0.35f)};

    Vec3 newKnee{};
    Vec3 newFoot{};
    SolveTwoBoneIK(thigh, knee, foot, target, poleHint, newKnee, newFoot);

    const Vec3 footDelta = newFoot - foot;
    pose.positions[calfId] = newKnee;
    pose.positions[footId] = newFoot;

    Vec3 newToe = toe + footDelta;
    if (newToe.y < groundY + 0.015f) {
        newToe.y = groundY + 0.015f;
    }
    pose.positions[toeId] = newToe;
}

} // namespace

void SolveTwoBoneIK(
    const Vec3& root,
    const Vec3& mid,
    const Vec3& end,
    const Vec3& target,
    const Vec3& poleHint,
    Vec3& outMid,
    Vec3& outEnd) {

    const float len1 = Length(mid - root);
    const float len2 = Length(end - mid);
    if (len1 < 1e-5f || len2 < 1e-5f) {
        outMid = mid;
        outEnd = end;
        return;
    }

    const Vec3 toTarget = target - root;
    const float rawDist = Length(toTarget);
    const Vec3 dir = (rawDist > 1e-5f) ? (toTarget / rawDist) : Vec3{0.0f, -1.0f, 0.0f};

    const float minReach = std::abs(len1 - len2) + 1e-4f;
    const float maxReach = (len1 + len2) - 1e-4f;
    const float dist = Clamp(rawDist, minReach, maxReach);

    // Analytic law of cosines at the root joint.
    const float cosA = Clamp((len1 * len1 + dist * dist - len2 * len2) / (2.0f * len1 * dist), -1.0f, 1.0f);
    const float sinA = std::sqrt(std::max(0.0f, 1.0f - cosA * cosA));

    // Bend direction lies in the plane spanned by dir and (poleHint - root).
    const Vec3 poleVec = poleHint - root;
    Vec3 bendDir = poleVec - dir * Dot(poleVec, dir);
    if (Length(bendDir) < 1e-4f) {
        const Vec3 midVec = mid - root;
        bendDir = midVec - dir * Dot(midVec, dir);
    }
    if (Length(bendDir) < 1e-4f) {
        bendDir = Cross(dir, {1.0f, 0.0f, 0.0f});
        if (Length(bendDir) < 1e-4f) {
            bendDir = Cross(dir, {0.0f, 0.0f, 1.0f});
        }
    }
    bendDir = Normalize(bendDir);

    outMid = root + dir * (len1 * cosA) + bendDir * (len1 * sinA);
    outEnd = root + dir * dist;
}

void ApplyFootGroundLock(
    Pose& pose,
    float groundY,
    float footHeightOffset) {

    LockLegToGround(pose, J_Thigh_L, J_Calf_L, J_Foot_L, J_Toe_L, pose.leftFootPlanted, groundY, footHeightOffset);
    LockLegToGround(pose, J_Thigh_R, J_Calf_R, J_Foot_R, J_Toe_R, pose.rightFootPlanted, groundY, footHeightOffset);
}

void ApplyLookAtAimIK(
    Pose& pose,
    const Vec3& targetWorld,
    float weight) {

    const float w = Clamp(weight, 0.0f, 1.0f);
    if (w < 1e-4f) {
        return;
    }

    const Vec3 neck = pose.positions[J_Neck];
    const Vec3 head = pose.positions[J_Head];
    const Vec3 neckToHead = head - neck;
    const float headLen = Length(neckToHead);
    if (headLen < 1e-4f) {
        return;
    }

    // Derive the head's current forward vector from character shoulder axis and neck-to-head up vector.
    const Vec3 shoulderLeft = Normalize(pose.positions[J_UpperArm_L] - pose.positions[J_UpperArm_R]);
    const Vec3 headUp = Normalize(neckToHead);
    Vec3 curForward = Cross(headUp, shoulderLeft);
    if (Length(curForward) < 1e-4f) {
        curForward = {0.0f, 0.0f, 1.0f};
    } else {
        curForward = Normalize(curForward);
    }

    const Vec3 toTarget = targetWorld - head;
    if (Length(toTarget) < 1e-4f) {
        return;
    }
    const Vec3 desiredDir = Normalize(toTarget);

    // Clamp angle to a realistic neck rotation range (~70 degrees).
    const float maxAngle = 70.0f * (kPi / 180.0f);
    const Quat fullDelta = Quat::FromTwoVectors(curForward, desiredDir);
    const float angle = 2.0f * std::acos(Clamp(std::abs(fullDelta.w), 0.0f, 1.0f));
    const float clampedRatio = (angle > maxAngle && angle > 1e-4f) ? (maxAngle / angle) : 1.0f;

    const Quat clampedDelta = Quat::Slerp(Quat::Identity(), fullDelta, clampedRatio * w);
    pose.positions[J_Head] = neck + clampedDelta.RotateVec(neckToHead);
}

} // namespace cs
