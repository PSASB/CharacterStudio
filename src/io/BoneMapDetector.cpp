#include "BoneMapDetector.h"

#include <algorithm>
#include <cctype>
#include <string_view>

namespace cs {
namespace {

std::string ToLower(std::string_view s) {
    std::string out;
    out.reserve(s.size());
    for (char c : s) {
        out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
    }
    return out;
}

std::string StripNamespace(std::string_view lowerName) {
    const size_t pos = lowerName.find_last_of("|:/.");
    if (pos == std::string_view::npos) {
        return std::string(lowerName);
    }
    // Preserve Rigify's ".001" / ".L" / ".R" suffixes by only stripping | : /
    const size_t nsPos = lowerName.find_last_of("|:/");
    if (nsPos == std::string_view::npos) {
        return std::string(lowerName);
    }
    return std::string(lowerName.substr(nsPos + 1));
}

bool ContainsToken(const std::vector<std::string>& lowerNames, std::string_view token) {
    for (const auto& name : lowerNames) {
        if (name.find(token) != std::string::npos) {
            return true;
        }
    }
    return false;
}

bool HasExactOrStripped(
    const std::vector<std::string>& lowerNames,
    const std::vector<std::string>& strippedNames,
    std::string_view token) {
    for (size_t i = 0; i < lowerNames.size(); ++i) {
        if (lowerNames[i] == token || strippedNames[i] == token) {
            return true;
        }
    }
    return false;
}

int FindBoneIndex(
    const std::vector<std::string>& lowerNames,
    const std::vector<std::string>& strippedNames,
    const std::initializer_list<const char*> candidates) {
    // Pass 1: exact lowercase match
    for (const char* cand : candidates) {
        for (size_t i = 0; i < lowerNames.size(); ++i) {
            if (lowerNames[i] == cand) {
                return static_cast<int>(i);
            }
        }
    }
    // Pass 2: namespace-stripped match (e.g. "Armature|pelvis" -> "pelvis")
    for (const char* cand : candidates) {
        const std::string strippedCand = StripNamespace(cand);
        for (size_t i = 0; i < strippedNames.size(); ++i) {
            if (strippedNames[i] == strippedCand) {
                return static_cast<int>(i);
            }
        }
    }
    return -1;
}

} // namespace

bool IsMetaHumanSkeleton(const std::vector<std::string>& boneNames) {
    if (boneNames.empty()) {
        return false;
    }

    std::vector<std::string> lowerNames;
    lowerNames.reserve(boneNames.size());
    for (const auto& n : boneNames) {
        lowerNames.push_back(ToLower(n));
    }

    const bool hasPelvis = ContainsToken(lowerNames, "pelvis");
    const bool hasClavicle = ContainsToken(lowerNames, "clavicle_l") || ContainsToken(lowerNames, "clavicle_r");
    const bool hasUpperArm = ContainsToken(lowerNames, "upperarm_l") || ContainsToken(lowerNames, "upperarm_r");

    // Strong MetaHuman-specific markers (absent on standard UE5 Mannequin skeletons)
    int mhMarkers = 0;
    if (ContainsToken(lowerNames, "spine_05")) ++mhMarkers;
    if (ContainsToken(lowerNames, "spine_04")) ++mhMarkers;
    if (ContainsToken(lowerNames, "thigh_twist_01_l")) ++mhMarkers;
    if (ContainsToken(lowerNames, "thigh_twist_01_r")) ++mhMarkers;
    if (ContainsToken(lowerNames, "calf_twist_01_l")) ++mhMarkers;
    if (ContainsToken(lowerNames, "upperarm_twist_01_l")) ++mhMarkers;
    if (ContainsToken(lowerNames, "facial_") || ContainsToken(lowerNames, "facemask")) ++mhMarkers;
    if (ContainsToken(lowerNames, "dhi") || ContainsToken(lowerNames, "metahuman")) ++mhMarkers;

    if (mhMarkers >= 2) {
        return true;
    }
    if (mhMarkers >= 1 && (hasPelvis || hasClavicle || hasUpperArm)) {
        return true;
    }
    return false;
}

BoneMapPreset DetectBoneMapPreset(const std::vector<std::string>& boneNames) {
    if (boneNames.empty()) {
        return BoneMapPreset::MetaHuman;
    }

    std::vector<std::string> lowerNames;
    std::vector<std::string> strippedNames;
    lowerNames.reserve(boneNames.size());
    strippedNames.reserve(boneNames.size());
    for (const auto& n : boneNames) {
        std::string low = ToLower(n);
        strippedNames.push_back(StripNamespace(low));
        lowerNames.push_back(std::move(low));
    }

    int scores[6] = {0, 0, 0, 0, 0, 0};

    // MetaHuman (index 0)
    if (ContainsToken(lowerNames, "spine_05")) scores[0] += 5;
    if (ContainsToken(lowerNames, "spine_04")) scores[0] += 3;
    if (ContainsToken(lowerNames, "thigh_twist_01_l")) scores[0] += 5;
    if (ContainsToken(lowerNames, "thigh_twist_01_r")) scores[0] += 3;
    if (ContainsToken(lowerNames, "clavicle_l")) scores[0] += 2;
    if (ContainsToken(lowerNames, "pelvis")) scores[0] += 2;
    if (ContainsToken(lowerNames, "upperarm_l")) scores[0] += 1;
    if (ContainsToken(lowerNames, "ball_l")) scores[0] += 1;

    // UE5 Mannequin (index 1)
    if (HasExactOrStripped(lowerNames, strippedNames, "pelvis")) scores[1] += 3;
    if (HasExactOrStripped(lowerNames, strippedNames, "spine_03")) scores[1] += 3;
    if (HasExactOrStripped(lowerNames, strippedNames, "upperarm_l")) scores[1] += 3;
    if (HasExactOrStripped(lowerNames, strippedNames, "clavicle_l")) scores[1] += 2;
    if (HasExactOrStripped(lowerNames, strippedNames, "ball_l")) scores[1] += 3;
    if (HasExactOrStripped(lowerNames, strippedNames, "calf_l")) scores[1] += 2;

    // If MetaHuman-exclusive markers are absent, ensure UE5Mannequin wins the tie.
    if (IsMetaHumanSkeleton(boneNames)) {
        scores[0] += 4;
    } else {
        scores[0] = std::min(scores[0], scores[1] > 0 ? scores[1] - 1 : 0);
    }

    // Mixamo (index 2)
    if (ContainsToken(lowerNames, "mixamorig:")) scores[2] += 6;
    if (ContainsToken(lowerNames, "mixamorig_")) scores[2] += 5;
    if (ContainsToken(lowerNames, "mixamorig")) scores[2] += 3;
    if (HasExactOrStripped(lowerNames, strippedNames, "leftupleg")) scores[2] += 3;
    if (HasExactOrStripped(lowerNames, strippedNames, "leftforearm")) scores[2] += 3;
    if (HasExactOrStripped(lowerNames, strippedNames, "lefttoebase")) scores[2] += 2;
    if (HasExactOrStripped(lowerNames, strippedNames, "leftarm")) scores[2] += 2;

    // CC4 (index 3)
    if (ContainsToken(lowerNames, "cc_base_hip")) scores[3] += 6;
    if (ContainsToken(lowerNames, "cc_base_pelvis")) scores[3] += 5;
    if (ContainsToken(lowerNames, "cc_base_waist")) scores[3] += 3;
    if (ContainsToken(lowerNames, "cc_base_l_upperarm")) scores[3] += 4;
    if (ContainsToken(lowerNames, "cc_base_l_thigh")) scores[3] += 3;
    if (ContainsToken(lowerNames, "cc_base_")) scores[3] += 2;

    // Rigify (index 4)
    if (ContainsToken(lowerNames, "def-spine")) scores[4] += 5;
    if (ContainsToken(lowerNames, "def-upper_arm.l")) scores[4] += 5;
    if (ContainsToken(lowerNames, "def-thigh.l")) scores[4] += 4;
    if (ContainsToken(lowerNames, "def-shoulder.l")) scores[4] += 3;
    if (ContainsToken(lowerNames, "def-shin.l")) scores[4] += 3;
    if (ContainsToken(lowerNames, "def-forearm.l")) scores[4] += 3;

    // VRM 1.0 (index 5)
    if (HasExactOrStripped(lowerNames, strippedNames, "leftupperarm")) scores[5] += 5;
    if (HasExactOrStripped(lowerNames, strippedNames, "rightupperleg")) scores[5] += 5;
    if (HasExactOrStripped(lowerNames, strippedNames, "leftlowerleg")) scores[5] += 4;
    if (HasExactOrStripped(lowerNames, strippedNames, "righttoes")) scores[5] += 3;
    if (HasExactOrStripped(lowerNames, strippedNames, "upperchest")) scores[5] += 3;
    if (HasExactOrStripped(lowerNames, strippedNames, "hips") &&
        HasExactOrStripped(lowerNames, strippedNames, "leftshoulder")) {
        scores[5] += 3;
    }

    int bestIdx = 0;
    int bestScore = scores[0];
    for (int i = 1; i < 6; ++i) {
        if (scores[i] > bestScore) {
            bestScore = scores[i];
            bestIdx = i;
        }
    }
    return static_cast<BoneMapPreset>(bestIdx);
}

std::array<int, J_Count> BuildCanonicalBoneMapping(
    const std::vector<std::string>& srcBoneNames,
    BoneMapPreset preset) {
    std::array<int, J_Count> map{};
    map.fill(-1);
    if (srcBoneNames.empty()) {
        return map;
    }

    std::vector<std::string> lowerNames;
    std::vector<std::string> strippedNames;
    lowerNames.reserve(srcBoneNames.size());
    strippedNames.reserve(srcBoneNames.size());
    for (const auto& n : srcBoneNames) {
        std::string low = ToLower(n);
        strippedNames.push_back(StripNamespace(low));
        lowerNames.push_back(std::move(low));
    }

    auto find = [&](std::initializer_list<const char*> cands) {
        return FindBoneIndex(lowerNames, strippedNames, cands);
    };

    switch (preset) {
        case BoneMapPreset::MetaHuman:
            map[J_Hips]       = find({"pelvis", "hips"});
            map[J_Spine01]    = find({"spine_01"});
            map[J_Spine02]    = find({"spine_02"});
            map[J_Chest]      = find({"spine_03", "spine_04", "spine_05"});
            map[J_Neck]       = find({"neck_01", "neck_02", "neck"});
            map[J_Head]       = find({"head"});
            map[J_Clavicle_L] = find({"clavicle_l"});
            map[J_Clavicle_R] = find({"clavicle_r"});
            map[J_UpperArm_L] = find({"upperarm_l"});
            map[J_UpperArm_R] = find({"upperarm_r"});
            map[J_LowerArm_L] = find({"lowerarm_l"});
            map[J_LowerArm_R] = find({"lowerarm_r"});
            map[J_Hand_L]     = find({"hand_l"});
            map[J_Hand_R]     = find({"hand_r"});
            map[J_Thigh_L]    = find({"thigh_l"});
            map[J_Thigh_R]    = find({"thigh_r"});
            map[J_Calf_L]     = find({"calf_l"});
            map[J_Calf_R]     = find({"calf_r"});
            map[J_Foot_L]     = find({"foot_l"});
            map[J_Foot_R]     = find({"foot_r"});
            map[J_Toe_L]      = find({"ball_l", "toe_l"});
            map[J_Toe_R]      = find({"ball_r", "toe_r"});
            break;

        case BoneMapPreset::UE5Mannequin:
            map[J_Hips]       = find({"pelvis", "hips"});
            map[J_Spine01]    = find({"spine_01"});
            map[J_Spine02]    = find({"spine_02"});
            map[J_Chest]      = find({"spine_03", "spine_04"});
            map[J_Neck]       = find({"neck_01", "neck"});
            map[J_Head]       = find({"head"});
            map[J_Clavicle_L] = find({"clavicle_l"});
            map[J_Clavicle_R] = find({"clavicle_r"});
            map[J_UpperArm_L] = find({"upperarm_l"});
            map[J_UpperArm_R] = find({"upperarm_r"});
            map[J_LowerArm_L] = find({"lowerarm_l"});
            map[J_LowerArm_R] = find({"lowerarm_r"});
            map[J_Hand_L]     = find({"hand_l"});
            map[J_Hand_R]     = find({"hand_r"});
            map[J_Thigh_L]    = find({"thigh_l"});
            map[J_Thigh_R]    = find({"thigh_r"});
            map[J_Calf_L]     = find({"calf_l"});
            map[J_Calf_R]     = find({"calf_r"});
            map[J_Foot_L]     = find({"foot_l"});
            map[J_Foot_R]     = find({"foot_r"});
            map[J_Toe_L]      = find({"ball_l", "toe_l"});
            map[J_Toe_R]      = find({"ball_r", "toe_r"});
            break;

        case BoneMapPreset::Mixamo:
            map[J_Hips]       = find({"mixamorig:hips", "mixamorig_hips", "hips"});
            map[J_Spine01]    = find({"mixamorig:spine", "mixamorig_spine", "spine"});
            map[J_Spine02]    = find({"mixamorig:spine1", "mixamorig_spine1", "spine1"});
            map[J_Chest]      = find({"mixamorig:spine2", "mixamorig_spine2", "spine2"});
            map[J_Neck]       = find({"mixamorig:neck", "mixamorig_neck", "neck"});
            map[J_Head]       = find({"mixamorig:head", "mixamorig_head", "head"});
            map[J_Clavicle_L] = find({"mixamorig:leftshoulder", "mixamorig_leftshoulder", "leftshoulder"});
            map[J_Clavicle_R] = find({"mixamorig:rightshoulder", "mixamorig_rightshoulder", "rightshoulder"});
            map[J_UpperArm_L] = find({"mixamorig:leftarm", "mixamorig_leftarm", "leftarm"});
            map[J_UpperArm_R] = find({"mixamorig:rightarm", "mixamorig_rightarm", "rightarm"});
            map[J_LowerArm_L] = find({"mixamorig:leftforearm", "mixamorig_leftforearm", "leftforearm"});
            map[J_LowerArm_R] = find({"mixamorig:rightforearm", "mixamorig_rightforearm", "rightforearm"});
            map[J_Hand_L]     = find({"mixamorig:lefthand", "mixamorig_lefthand", "lefthand"});
            map[J_Hand_R]     = find({"mixamorig:righthand", "mixamorig_righthand", "righthand"});
            map[J_Thigh_L]    = find({"mixamorig:leftupleg", "mixamorig_leftupleg", "leftupleg"});
            map[J_Thigh_R]    = find({"mixamorig:rightupleg", "mixamorig_rightupleg", "rightupleg"});
            map[J_Calf_L]     = find({"mixamorig:leftleg", "mixamorig_leftleg", "leftleg"});
            map[J_Calf_R]     = find({"mixamorig:rightleg", "mixamorig_rightleg", "rightleg"});
            map[J_Foot_L]     = find({"mixamorig:leftfoot", "mixamorig_leftfoot", "leftfoot"});
            map[J_Foot_R]     = find({"mixamorig:rightfoot", "mixamorig_rightfoot", "rightfoot"});
            map[J_Toe_L]      = find({"mixamorig:lefttoebase", "mixamorig_lefttoebase", "lefttoebase"});
            map[J_Toe_R]      = find({"mixamorig:righttoebase", "mixamorig_righttoebase", "righttoebase"});
            break;

        case BoneMapPreset::CC4:
            map[J_Hips]       = find({"cc_base_hip", "cc_base_pelvis"});
            map[J_Spine01]    = find({"cc_base_waist"});
            map[J_Spine02]    = find({"cc_base_spine01"});
            map[J_Chest]      = find({"cc_base_spine02"});
            map[J_Neck]       = find({"cc_base_necktwist01", "cc_base_neck"});
            map[J_Head]       = find({"cc_base_head"});
            map[J_Clavicle_L] = find({"cc_base_l_clavicle"});
            map[J_Clavicle_R] = find({"cc_base_r_clavicle"});
            map[J_UpperArm_L] = find({"cc_base_l_upperarm"});
            map[J_UpperArm_R] = find({"cc_base_r_upperarm"});
            map[J_LowerArm_L] = find({"cc_base_l_forearm"});
            map[J_LowerArm_R] = find({"cc_base_r_forearm"});
            map[J_Hand_L]     = find({"cc_base_l_hand"});
            map[J_Hand_R]     = find({"cc_base_r_hand"});
            map[J_Thigh_L]    = find({"cc_base_l_thigh"});
            map[J_Thigh_R]    = find({"cc_base_r_thigh"});
            map[J_Calf_L]     = find({"cc_base_l_calf"});
            map[J_Calf_R]     = find({"cc_base_r_calf"});
            map[J_Foot_L]     = find({"cc_base_l_foot"});
            map[J_Foot_R]     = find({"cc_base_r_foot"});
            map[J_Toe_L]      = find({"cc_base_l_toebase"});
            map[J_Toe_R]      = find({"cc_base_r_toebase"});
            break;

        case BoneMapPreset::Rigify:
            map[J_Hips]       = find({"def-spine"});
            map[J_Spine01]    = find({"def-spine.001"});
            map[J_Spine02]    = find({"def-spine.002"});
            map[J_Chest]      = find({"def-spine.003"});
            map[J_Neck]       = find({"def-spine.004"});
            map[J_Head]       = find({"def-spine.006", "def-spine.005"});
            map[J_Clavicle_L] = find({"def-shoulder.l"});
            map[J_Clavicle_R] = find({"def-shoulder.r"});
            map[J_UpperArm_L] = find({"def-upper_arm.l"});
            map[J_UpperArm_R] = find({"def-upper_arm.r"});
            map[J_LowerArm_L] = find({"def-forearm.l"});
            map[J_LowerArm_R] = find({"def-forearm.r"});
            map[J_Hand_L]     = find({"def-hand.l"});
            map[J_Hand_R]     = find({"def-hand.r"});
            map[J_Thigh_L]    = find({"def-thigh.l"});
            map[J_Thigh_R]    = find({"def-thigh.r"});
            map[J_Calf_L]     = find({"def-shin.l"});
            map[J_Calf_R]     = find({"def-shin.r"});
            map[J_Foot_L]     = find({"def-foot.l"});
            map[J_Foot_R]     = find({"def-foot.r"});
            map[J_Toe_L]      = find({"def-toe.l"});
            map[J_Toe_R]      = find({"def-toe.r"});
            break;

        case BoneMapPreset::VRM: {
            const int upperChest = find({"upperchest"});
            const int chest = find({"chest"});
            map[J_Hips]       = find({"hips"});
            map[J_Spine01]    = find({"spine"});
            if (upperChest >= 0) {
                map[J_Spine02] = chest;
                map[J_Chest]   = upperChest;
            } else {
                map[J_Spine02] = -1;
                map[J_Chest]   = chest;
            }
            map[J_Neck]       = find({"neck"});
            map[J_Head]       = find({"head"});
            map[J_Clavicle_L] = find({"leftshoulder"});
            map[J_Clavicle_R] = find({"rightshoulder"});
            map[J_UpperArm_L] = find({"leftupperarm"});
            map[J_UpperArm_R] = find({"rightupperarm"});
            map[J_LowerArm_L] = find({"leftlowerarm"});
            map[J_LowerArm_R] = find({"rightlowerarm"});
            map[J_Hand_L]     = find({"lefthand"});
            map[J_Hand_R]     = find({"righthand"});
            map[J_Thigh_L]    = find({"leftupperleg"});
            map[J_Thigh_R]    = find({"rightupperleg"});
            map[J_Calf_L]     = find({"leftlowerleg"});
            map[J_Calf_R]     = find({"rightlowerleg"});
            map[J_Foot_L]     = find({"leftfoot"});
            map[J_Foot_R]     = find({"rightfoot"});
            map[J_Toe_L]      = find({"lefttoes"});
            map[J_Toe_R]      = find({"righttoes"});
            break;
        }
    }

    return map;
}

} // namespace cs
