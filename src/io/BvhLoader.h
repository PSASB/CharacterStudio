#pragma once

#include "AssetBundle.h"

#include <string>

namespace cs {

// Parses a Biovision Hierarchy (.bvh) motion capture clip (LAFAN1, 100STYLE, CMU, etc.)
// and evaluates world-space joint positions for every frame.
bool LoadBvhClip(const std::string& path, ImportedClip& outClip, std::string& outError);

// Convenience loader that populates bones (from frame 0) and clips in an ImportedCharacter.
bool LoadBvhCharacter(const std::string& path, ImportedCharacter& outChar, std::string& outError);

} // namespace cs
