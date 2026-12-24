#pragma once

#include "../core/Math.h"
#include "../core/Types.h"
#include "../rig/Skeleton.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cfloat>
#include <cstdint>
#include <string>
#include <vector>

namespace cs {

struct SubMesh {
    std::string name;
    MeshData mesh;
    int materialIndex = -1;
};

struct MaterialSlot {
    std::string name;
    std::string albedoPath;
    std::string normalPath;
    std::string roughnessPath;
    std::string metallicPath;
    std::vector<uint8_t> albedoBytes;
    std::vector<uint8_t> normalBytes;
    std::vector<uint8_t> roughnessBytes;
    std::vector<uint8_t> metallicBytes;
    Vec3 baseColor{0.72f, 0.70f, 0.67f};
    float metallic = 0.08f;
    float roughness = 0.48f;
    float alphaCutoff = 0.0f; // > 0 enables alpha-cutout hair cards / eyelashes
};

inline bool IsLikelyHairMaterialName(const std::string& name) {
    std::string low;
    low.reserve(name.size());
    for (char c : name) low.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
    return low.find("hair") != std::string::npos ||
           low.find("lash") != std::string::npos ||
           low.find("brow") != std::string::npos ||
           low.find("beard") != std::string::npos ||
           low.find("fur") != std::string::npos ||
           low.find("strand") != std::string::npos;
}

struct ImportedBone {
    std::string name;
    int parentIndex = -1;
    Vec3 localBindPos{};
    Vec3 worldBindPos{};
};

struct ImportedClip {
    std::string name;
    float fps = 30.0f;
    int frameCount = 0;
    std::vector<std::string> jointNames;
    // Flattened array indexed as [frame * jointNames.size() + jointIndex]
    std::vector<Vec3> jointPositions;
};

struct ImportedCharacter {
    std::string sourcePath;
    BoneMapPreset detectedPreset = BoneMapPreset::MetaHuman;
    bool isMetaHuman = false;
    std::vector<SubMesh> submeshes;
    std::vector<MaterialSlot> materials;
    std::vector<ImportedBone> bones;
    std::vector<std::string> blendShapeNames;
    std::vector<ImportedClip> clips;
    // Flattened & normalized to ~1.78m height with Y = 0 floor
    MeshData mergedMesh;
    std::array<int, J_Count> boneMap{};

    ImportedCharacter() {
        boneMap.fill(-1);
    }

    void Clear() {
        sourcePath.clear();
        detectedPreset = BoneMapPreset::MetaHuman;
        isMetaHuman = false;
        submeshes.clear();
        materials.clear();
        bones.clear();
        blendShapeNames.clear();
        clips.clear();
        mergedMesh.Clear();
        boneMap.fill(-1);
    }
};

// Rebuilds mergedMesh from submeshes, then normalizes height to targetHeightMeters
// (default ~1.78m) centered in X/Z with minimum Y resting on Y = 0.
inline void NormalizeImportedCharacter(ImportedCharacter& character, float targetHeightMeters = 1.78f) {
    character.mergedMesh.Clear();

    size_t totalVerts = 0;
    size_t totalIndices = 0;
    for (const auto& sm : character.submeshes) {
        totalVerts += sm.mesh.vertices.size();
        totalIndices += sm.mesh.indices.size();
    }
    character.mergedMesh.vertices.reserve(totalVerts);
    character.mergedMesh.indices.reserve(totalIndices);

    for (const auto& sm : character.submeshes) {
        const uint32_t baseVertex = static_cast<uint32_t>(character.mergedMesh.vertices.size());
        character.mergedMesh.vertices.insert(
            character.mergedMesh.vertices.end(),
            sm.mesh.vertices.begin(),
            sm.mesh.vertices.end());
        for (uint32_t idx : sm.mesh.indices) {
            character.mergedMesh.indices.push_back(baseVertex + idx);
        }
    }

    if (character.mergedMesh.vertices.empty()) {
        return;
    }

    Vec3 mn{FLT_MAX, FLT_MAX, FLT_MAX};
    Vec3 mx{-FLT_MAX, -FLT_MAX, -FLT_MAX};
    for (const auto& v : character.mergedMesh.vertices) {
        mn.x = std::min(mn.x, v.pos.x);
        mn.y = std::min(mn.y, v.pos.y);
        mn.z = std::min(mn.z, v.pos.z);
        mx.x = std::max(mx.x, v.pos.x);
        mx.y = std::max(mx.y, v.pos.y);
        mx.z = std::max(mx.z, v.pos.z);
    }

    const float height = std::max(0.001f, mx.y - mn.y);
    const float scale = targetHeightMeters / height;
    const float cx = (mn.x + mx.x) * 0.5f;
    const float cz = (mn.z + mx.z) * 0.5f;

    auto xformPos = [&](Vec3& p) {
        p.x = (p.x - cx) * scale;
        p.y = (p.y - mn.y) * scale;
        p.z = (p.z - cz) * scale;
    };

    for (auto& v : character.mergedMesh.vertices) {
        xformPos(v.pos);
    }
    for (auto& sm : character.submeshes) {
        for (auto& v : sm.mesh.vertices) {
            xformPos(v.pos);
        }
    }
    for (auto& bone : character.bones) {
        xformPos(bone.worldBindPos);
        bone.localBindPos = bone.localBindPos * scale;
    }
}

// Dispatches loading by file extension (.fbx, .glb, .gltf, .bvh).
bool LoadCharacterAsset(const std::string& path, ImportedCharacter& outChar, std::string& outError);

} // namespace cs
