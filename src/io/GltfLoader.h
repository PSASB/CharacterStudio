#pragma once

#include "AssetBundle.h"

#include <string>

namespace cs {

// Loads a glTF 2.0 (.gltf) or binary glTF (.glb) character using cgltf,
// detects the bone-map preset, and normalizes the character to ~1.78m standing at Y = 0.
bool LoadGltfCharacter(const std::string& path, ImportedCharacter& outChar, std::string& outError);

} // namespace cs
