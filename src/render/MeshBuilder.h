#pragma once

#include "../anim/PoseLibrary.h"
#include "../core/Types.h"

#include <vector>

namespace cs {

// Generates a smooth, sculptural articulated studio character mesh from the live skeleton pose.
void BuildStudioCharacterMesh(const Pose& pose, int selectedJoint, MeshData& outMesh);

// Builds subtle ground contact shadow disc right under the character's feet.
void BuildGroundShadowDisc(const Pose& pose, MeshData& outMesh);

// Builds fading radial grid, hairline skeleton overlay, gizmo ring, trajectory ribbons, and foot-contact rings.
void BuildViewportOverlayLines(const StudioState& state, const Pose& pose, std::vector<LineVertex>& outLines);

} // namespace cs
