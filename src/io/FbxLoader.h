#pragma once

#include "AssetBundle.h"

#include <string>

namespace cs {

// Loads an FBX character (meshes, normals, material colors, texture paths,
// top skin weight per vertex, skeleton hierarchy, blendshape names) using ufbx,
// detects the bone-map preset, and normalizes the character to ~1.78m standing at Y = 0.
bool LoadFbxCharacter(const std::string& path, ImportedCharacter& outChar, std::string& outError);

} // namespace cs
