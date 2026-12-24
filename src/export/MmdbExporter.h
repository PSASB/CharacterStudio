#pragma once

#include "../motion_matching/MotionDatabase.h"

#include <string>

namespace cs {

// Writes a compact binary .mmdb database compatible with cs::rt::MotionDatabase
// (magic 0x42444D4D, version 1, mean/std normalization included) and an optional
// human-readable JSON schema file describing feature layout and clips.
bool SaveMmdbFile(
    const std::string& path,
    const std::string& schemaJsonPath,
    const MotionDatabase& db);

} // namespace cs
