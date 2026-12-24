#pragma once

// CharacterStudio Runtime SDK — Motion Matching Loader & Evaluator
// License: MIT. Zero external dependencies, engine-agnostic C++20 header-only.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <limits>
#include <string>
#include <string_view>
#include <vector>

namespace cs::rt {

constexpr uint32_t kMmdbMagic = 0x42444D4Du; // "MMDB" little-endian
constexpr uint32_t kMmdbVersion = 1u;

struct MmdbHeader {
    uint32_t magic = kMmdbMagic;
    uint32_t version = kMmdbVersion;
    uint32_t frameCount = 0;
    uint32_t featureDim = 0;
    uint32_t boneCount = 0;
    float sampleRateHz = 30.0f;
};

static_assert(sizeof(MmdbHeader) == 24, "MmdbHeader must remain 24 bytes packed");

struct QueryInput {
    float desiredPosX[4] = {};
    float desiredPosZ[4] = {};
    float desiredDirX[4] = {}; // Only [0..1] used for +0.4s and +1.0s when featureDim == 18
    float desiredDirZ[4] = {};
    float leftFootX = 0.0f;
    float leftFootZ = 0.0f;
    float rightFootX = 0.0f;
    float rightFootZ = 0.0f;
    float hipVelX = 0.0f;
    float hipVelZ = 0.0f;
    float weightTrajPos = 1.0f;
    float weightTrajDir = 0.85f;
    float weightFootPos = 0.75f;
    float weightHipVel = 0.80f;
    bool includePoseAndVel = false;
    uint32_t tagMask = 0xFFFFFFFFu;
};

struct QueryResult {
    uint32_t clipIndex = 0;
    uint32_t frameIndex = 0;
    float totalCost = 0.0f;
    bool valid = false;
};

// Binary file layout after MmdbHeader:
//   float    mean[featureDim]
//   float    stdDev[featureDim]
//   uint32_t clipIndices[frameCount]
//   uint32_t frameIndices[frameCount]
//   uint32_t tags[frameCount]
//   float    normalizedFeatures[frameCount * featureDim]
class MotionDatabase {
public:
    bool LoadFromFile(std::string_view path) {
        Clear();

        std::ifstream in(std::string(path), std::ios::binary);
        if (!in.is_open()) {
            return false;
        }

        MmdbHeader hdr{};
        if (!in.read(reinterpret_cast<char*>(&hdr), static_cast<std::streamsize>(sizeof(hdr)))) {
            return false;
        }

        if (hdr.magic != kMmdbMagic || hdr.version != kMmdbVersion) {
            return false;
        }
        if (hdr.frameCount == 0 || hdr.featureDim == 0 || hdr.featureDim > 4096) {
            return false;
        }
        if (hdr.sampleRateHz <= 0.0f || !std::isfinite(hdr.sampleRateHz)) {
            return false;
        }

        // Guard against unreasonable allocation from corrupted headers.
        const uint64_t totalFeatureFloats =
            static_cast<uint64_t>(hdr.frameCount) * static_cast<uint64_t>(hdr.featureDim);
        if (totalFeatureFloats > 64ull * 1024ull * 1024ull) {
            return false;
        }

        std::vector<float> mean(hdr.featureDim);
        std::vector<float> stdDev(hdr.featureDim);
        std::vector<uint32_t> clipIndices(hdr.frameCount);
        std::vector<uint32_t> frameIndices(hdr.frameCount);
        std::vector<uint32_t> tags(hdr.frameCount);
        std::vector<float> features(static_cast<size_t>(totalFeatureFloats));

        auto readArray = [&in](auto& vec) -> bool {
            const auto bytes = static_cast<std::streamsize>(vec.size() * sizeof(vec[0]));
            return static_cast<bool>(in.read(reinterpret_cast<char*>(vec.data()), bytes));
        };

        if (!readArray(mean) ||
            !readArray(stdDev) ||
            !readArray(clipIndices) ||
            !readArray(frameIndices) ||
            !readArray(tags) ||
            !readArray(features)) {
            return false;
        }

        for (float& s : stdDev) {
            if (!std::isfinite(s) || s < 1e-5f) {
                s = 1.0f;
            }
        }

        m_header = hdr;
        m_mean = std::move(mean);
        m_stdDev = std::move(stdDev);
        m_clipIndices = std::move(clipIndices);
        m_frameIndices = std::move(frameIndices);
        m_tags = std::move(tags);
        m_features = std::move(features);
        return true;
    }

    void Clear() {
        m_header = {};
        m_mean.clear();
        m_stdDev.clear();
        m_clipIndices.clear();
        m_frameIndices.clear();
        m_tags.clear();
        m_features.clear();
    }

    bool IsLoaded() const { return !m_features.empty(); }
    const MmdbHeader& Header() const { return m_header; }
    uint32_t FrameCount() const { return m_header.frameCount; }
    uint32_t FeatureDim() const { return m_header.featureDim; }
    float SampleRateHz() const { return m_header.sampleRateHz; }

    const std::vector<float>& Mean() const { return m_mean; }
    const std::vector<float>& StdDev() const { return m_stdDev; }
    const std::vector<uint32_t>& ClipIndices() const { return m_clipIndices; }
    const std::vector<uint32_t>& FrameIndices() const { return m_frameIndices; }
    const std::vector<uint32_t>& Tags() const { return m_tags; }

    const float* GetNormalizedFeature(uint32_t rowIndex) const {
        if (rowIndex >= m_header.frameCount) {
            return nullptr;
        }
        return m_features.data() + static_cast<size_t>(rowIndex) * m_header.featureDim;
    }

    QueryResult Search(const QueryInput& query) const {
        if (!IsLoaded() || m_header.featureDim < 12) {
            return {};
        }

        std::vector<float> raw(m_header.featureDim, 0.0f);
        std::vector<float> weights(m_header.featureDim, 0.0f);

        for (size_t i = 0; i < 4; ++i) {
            raw[i * 2 + 0] = query.desiredPosX[i];
            raw[i * 2 + 1] = query.desiredPosZ[i];
            weights[i * 2 + 0] = query.weightTrajPos;
            weights[i * 2 + 1] = query.weightTrajPos;
        }
        for (size_t i = 0; i < 2; ++i) {
            raw[8 + i * 2 + 0] = query.desiredDirX[i];
            raw[8 + i * 2 + 1] = query.desiredDirZ[i];
            weights[8 + i * 2 + 0] = query.weightTrajDir;
            weights[8 + i * 2 + 1] = query.weightTrajDir;
        }
        if (query.includePoseAndVel && m_header.featureDim >= 18) {
            raw[12] = query.leftFootX;
            raw[13] = query.leftFootZ;
            raw[14] = query.rightFootX;
            raw[15] = query.rightFootZ;
            weights[12] = query.weightFootPos;
            weights[13] = query.weightFootPos;
            weights[14] = query.weightFootPos;
            weights[15] = query.weightFootPos;

            raw[16] = query.hipVelX;
            raw[17] = query.hipVelZ;
            weights[16] = query.weightHipVel;
            weights[17] = query.weightHipVel;
        }

        return SearchRaw(raw.data(), query.tagMask, weights.data());
    }

    QueryResult SearchRaw(
        const float* rawFeatures,
        uint32_t tagMask = 0xFFFFFFFFu,
        const float* optionalWeights = nullptr) const {
        QueryResult best{};
        if (!IsLoaded() || rawFeatures == nullptr) {
            return best;
        }

        const size_t dim = m_header.featureDim;
        std::vector<float> qNorm(dim);
        std::vector<float> wSq(dim, 1.0f);
        for (size_t d = 0; d < dim; ++d) {
            qNorm[d] = (rawFeatures[d] - m_mean[d]) / m_stdDev[d];
            if (optionalWeights != nullptr) {
                const float w = std::max(0.0f, optionalWeights[d]);
                wSq[d] = w * w;
            }
        }

        float bestCost = std::numeric_limits<float>::max();
        for (uint32_t i = 0; i < m_header.frameCount; ++i) {
            if ((m_tags[i] & tagMask) == 0u) {
                continue;
            }
            const float* row = m_features.data() + static_cast<size_t>(i) * dim;
            float cost = 0.0f;
            for (size_t d = 0; d < dim; ++d) {
                const float diff = qNorm[d] - row[d];
                cost += wSq[d] * diff * diff;
            }
            if (cost < bestCost) {
                bestCost = cost;
                best.clipIndex = m_clipIndices[i];
                best.frameIndex = m_frameIndices[i];
                best.totalCost = cost;
                best.valid = true;
            }
        }
        return best;
    }

private:
    MmdbHeader m_header{};
    std::vector<float> m_mean;
    std::vector<float> m_stdDev;
    std::vector<uint32_t> m_clipIndices;
    std::vector<uint32_t> m_frameIndices;
    std::vector<uint32_t> m_tags;
    std::vector<float> m_features;
};

} // namespace cs::rt
