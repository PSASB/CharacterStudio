#pragma once

// CharacterStudio Runtime SDK — Motion Matching Loader & Evaluator (v0.1 Header Stub)
// Target license: MIT. Engine-agnostic C++20 interface finalized in Milestone M6.

#include <cstdint>
#include <string_view>
#include <vector>

namespace cs::rt {

constexpr uint32_t kMmdbMagic = 0x42444D4Du; // "MMDB"
constexpr uint32_t kMmdbVersion = 1;

struct MmdbHeader {
    uint32_t magic = kMmdbMagic;
    uint32_t version = kMmdbVersion;
    uint32_t frameCount = 0;
    uint32_t featureDim = 0;
    uint32_t boneCount = 0;
    float sampleRateHz = 30.0f;
};

struct QueryInput {
    float desiredPosX[4] = {};
    float desiredPosZ[4] = {};
    float desiredDirX[4] = {};
    float desiredDirZ[4] = {};
    uint32_t tagMask = 0xFFFFFFFFu;
};

struct QueryResult {
    uint32_t clipIndex = 0;
    uint32_t frameIndex = 0;
    float totalCost = 0.0f;
};

class MotionDatabase {
public:
    bool LoadFromFile(std::string_view /*path*/) { return false; } // Implemented in M6
    bool IsLoaded() const { return !m_features.empty(); }
    const MmdbHeader& Header() const { return m_header; }
    QueryResult Search(const QueryInput& /*query*/) const { return {}; }

private:
    MmdbHeader m_header{};
    std::vector<float> m_features;
};

} // namespace cs::rt
