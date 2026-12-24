#include "Skeleton.h"

namespace cs {

static const std::array<JointInfo, J_Count> kHierarchy = {{
    {"Hips",        -1},
    {"Spine_01",    J_Hips},
    {"Spine_02",    J_Spine01},
    {"Chest",       J_Spine02},
    {"Neck",        J_Chest},
    {"Head",        J_Neck},
    {"Clavicle_L",  J_Chest},
    {"Clavicle_R",  J_Chest},
    {"UpperArm_L",  J_Clavicle_L},
    {"UpperArm_R",  J_Clavicle_R},
    {"LowerArm_L",  J_UpperArm_L},
    {"LowerArm_R",  J_UpperArm_R},
    {"Hand_L",      J_LowerArm_L},
    {"Hand_R",      J_LowerArm_R},
    {"Thigh_L",     J_Hips},
    {"Thigh_R",     J_Hips},
    {"Calf_L",      J_Thigh_L},
    {"Calf_R",      J_Thigh_R},
    {"Foot_L",      J_Calf_L},
    {"Foot_R",      J_Calf_R},
    {"Toe_L",       J_Foot_L},
    {"Toe_R",       J_Foot_R},
}};

const std::array<JointInfo, J_Count>& GetSkeletonHierarchy() {
    return kHierarchy;
}

const char* GetBoneMapPresetLabel(int presetIndex) {
    switch (presetIndex) {
        case 0: return "MetaHuman";
        case 1: return "UE5 Mannequin";
        case 2: return "Mixamo";
        case 3: return "CC4";
        case 4: return "Rigify";
        case 5: return "VRM 1.0";
        default: return "Custom";
    }
}

} // namespace cs
