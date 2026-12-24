#pragma once

#include "../core/Types.h"

#include <string>

namespace cs {

// Loads Wavefront .obj files, normalizes height to ~1.78m standing at Y=0,
// and synthesizes smooth normals when missing.
bool LoadObjMesh(const std::string& path, MeshData& outMesh, std::string& outError);

} // namespace cs
