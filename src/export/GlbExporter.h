#pragma once

#include "../core/Types.h"
#include "../rig/Skeleton.h"

#include <string>

namespace cs {

// Writes a self-contained binary glTF 2.0 (.glb) file with POSITION, NORMAL,
// COLOR_0, and uint32 triangle indices. When optionalSkeleton is provided,
// an articulated skeleton node hierarchy is also embedded.
bool ExportGlb(
    const std::string& path,
    const MeshData& mesh,
    const Pose* optionalSkeleton = nullptr,
    const std::string& assetName = "CharacterStudio_Asset");

} // namespace cs
