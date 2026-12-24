#pragma once

#include "Types.h"

#include <string>

namespace cs {

bool SaveProjectFile(const std::string& path, const StudioState& state);
bool LoadProjectFile(const std::string& path, StudioState& state);

} // namespace cs
