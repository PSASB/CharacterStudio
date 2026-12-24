#pragma once

#include "../core/Types.h"
#include "../rig/Skeleton.h"

#include <array>
#include <string>
#include <vector>

namespace cs {

// Auto-detects the most likely rig naming preset from a list of bone names
// using case-insensitive token matching.
BoneMapPreset DetectBoneMapPreset(const std::vector<std::string>& boneNames);

// Returns true if the bone list matches MetaHuman-specific naming conventions
// (e.g. spine_05, thigh_twist_01_l, facial/head rig markers alongside pelvis/clavicle_l).
bool IsMetaHumanSkeleton(const std::vector<std::string>& boneNames);

// Maps each canonical cs::JointId to an index into srcBoneNames (or -1 if unmapped).
std::array<int, J_Count> BuildCanonicalBoneMapping(
    const std::vector<std::string>& srcBoneNames,
    BoneMapPreset preset);

} // namespace cs
