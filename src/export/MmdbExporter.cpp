#include "MmdbExporter.h"
#include "../../runtime_sdk/motion_matching_rt.h"

#include <cstdint>
#include <fstream>
#include <vector>

namespace cs {

namespace {

constexpr const char* kFeatureNames[kFeatureDim] = {
    "traj_pos_02s_x", "traj_pos_02s_z",
    "traj_pos_04s_x", "traj_pos_04s_z",
    "traj_pos_06s_x", "traj_pos_06s_z",
    "traj_pos_10s_x", "traj_pos_10s_z",
    "traj_dir_04s_x", "traj_dir_04s_z",
    "traj_dir_10s_x", "traj_dir_10s_z",
    "foot_l_local_x", "foot_l_local_z",
    "foot_r_local_x", "foot_r_local_z",
    "hip_vel_x",      "hip_vel_z"
};

std::string EscapeJsonString(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 4);
    for (char c : s) {
        if (c == '\"' || c == '\\') out.push_back('\\');
        out.push_back(c);
    }
    return out;
}

template <typename T>
bool WriteVector(std::ofstream& out, const std::vector<T>& vec) {
    if (vec.empty()) {
        return true;
    }
    const auto bytes = static_cast<std::streamsize>(vec.size() * sizeof(T));
    return static_cast<bool>(out.write(reinterpret_cast<const char*>(vec.data()), bytes));
}

} // namespace

bool SaveMmdbFile(
    const std::string& path,
    const std::string& schemaJsonPath,
    const MotionDatabase& db) {
    if (path.empty() || !db.IsBuilt() || db.FrameCount() == 0) {
        return false;
    }

    const auto& entries = db.Entries();
    const auto& normFeatures = db.NormalizedFeatures();
    const auto& mean = db.Mean();
    const auto& stdDev = db.StdDev();
    const auto& clips = db.Clips();

    const uint32_t frameCount = static_cast<uint32_t>(entries.size());
    const uint32_t featureDim = static_cast<uint32_t>(kFeatureDim);

    rt::MmdbHeader header{};
    header.magic = rt::kMmdbMagic;
    header.version = rt::kMmdbVersion;
    header.frameCount = frameCount;
    header.featureDim = featureDim;
    header.boneCount = static_cast<uint32_t>(J_Count);
    header.sampleRateHz = db.SampleRateHz();

    std::vector<float> meanVec(mean.begin(), mean.end());
    std::vector<float> stdVec(stdDev.begin(), stdDev.end());
    std::vector<uint32_t> clipIndices(frameCount);
    std::vector<uint32_t> frameIndices(frameCount);
    std::vector<uint32_t> tags(frameCount);
    std::vector<float> flatFeatures;
    flatFeatures.reserve(static_cast<size_t>(frameCount) * static_cast<size_t>(featureDim));

    for (size_t i = 0; i < entries.size(); ++i) {
        clipIndices[i] = entries[i].clipIdx;
        frameIndices[i] = entries[i].frameIdx;
        tags[i] = entries[i].tag;
        const auto& row = normFeatures[i];
        flatFeatures.insert(flatFeatures.end(), row.begin(), row.end());
    }

    {
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        if (!out.is_open()) {
            return false;
        }
        if (!out.write(reinterpret_cast<const char*>(&header), static_cast<std::streamsize>(sizeof(header)))) {
            return false;
        }
        if (!WriteVector(out, meanVec) ||
            !WriteVector(out, stdVec) ||
            !WriteVector(out, clipIndices) ||
            !WriteVector(out, frameIndices) ||
            !WriteVector(out, tags) ||
            !WriteVector(out, flatFeatures)) {
            return false;
        }
        if (!out.good()) {
            return false;
        }
    }

    if (!schemaJsonPath.empty()) {
        std::ofstream json(schemaJsonPath, std::ios::trunc);
        if (!json.is_open()) {
            return false;
        }
        json << "{\n";
        json << "  \"format\": \"CharacterStudio.MMDB\",\n";
        json << "  \"magic\": \"0x42444D4D\",\n";
        json << "  \"version\": " << header.version << ",\n";
        json << "  \"frameCount\": " << header.frameCount << ",\n";
        json << "  \"featureDim\": " << header.featureDim << ",\n";
        json << "  \"boneCount\": " << header.boneCount << ",\n";
        json << "  \"sampleRateHz\": " << header.sampleRateHz << ",\n";
        json << "  \"features\": [\n";
        for (size_t d = 0; d < kFeatureDim; ++d) {
            json << "    {\"index\": " << d
                 << ", \"name\": \"" << kFeatureNames[d] << "\""
                 << ", \"mean\": " << mean[d]
                 << ", \"std\": " << stdDev[d] << "}";
            if (d + 1 < kFeatureDim) json << ",";
            json << "\n";
        }
        json << "  ],\n";
        json << "  \"clips\": [\n";
        for (size_t c = 0; c < clips.size(); ++c) {
            json << "    {\"index\": " << c
                 << ", \"name\": \"" << EscapeJsonString(clips[c].name) << "\""
                 << ", \"tag\": " << clips[c].tag
                 << ", \"fps\": " << clips[c].fps
                 << ", \"frameCount\": " << clips[c].frames.size() << "}";
            if (c + 1 < clips.size()) json << ",";
            json << "\n";
        }
        json << "  ]\n";
        json << "}\n";
        if (!json.good()) {
            return false;
        }
    }

    return true;
}

} // namespace cs
