#pragma once

#include "../core/Math.h"

#include <array>
#include <vector>

namespace cs {

enum JointId : int {
    J_Hips = 0,
    J_Spine01,
    J_Spine02,
    J_Chest,
    J_Neck,
    J_Head,
    J_Clavicle_L,
    J_Clavicle_R,
    J_UpperArm_L,
    J_UpperArm_R,
    J_LowerArm_L,
    J_LowerArm_R,
    J_Hand_L,
    J_Hand_R,
    J_Thigh_L,
    J_Thigh_R,
    J_Calf_L,
    J_Calf_R,
    J_Foot_L,
    J_Foot_R,
    J_Toe_L,
    J_Toe_R,
    J_Count
};

struct JointInfo {
    const char* name;
    int parent;
};

struct Pose {
    std::array<Vec3, J_Count> positions{};
    bool leftFootPlanted = true;
    bool rightFootPlanted = true;
    float speedMps = 0.0f;
};

const std::array<JointInfo, J_Count>& GetSkeletonHierarchy();
const char* GetBoneMapPresetLabel(int presetIndex);

} // namespace cs
