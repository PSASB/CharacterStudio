#include "../src/io/AssetBundle.h"
#include "../src/io/BoneMapDetector.h"
#include "../src/io/BvhLoader.h"
#include "../src/io/GltfLoader.h"

#include <cassert>
#include <cfloat>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace {

bool Approx(float a, float b, float eps = 1e-3f) {
    return std::fabs(a - b) <= eps;
}

std::string Base64Encode(const std::vector<uint8_t>& data) {
    static constexpr char kTable[] =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve(((data.size() + 2) / 3) * 4);
    for (size_t i = 0; i < data.size(); i += 3) {
        const uint32_t b0 = data[i];
        const uint32_t b1 = (i + 1 < data.size()) ? data[i + 1] : 0;
        const uint32_t b2 = (i + 2 < data.size()) ? data[i + 2] : 0;
        const uint32_t triple = (b0 << 16) | (b1 << 8) | b2;
        out.push_back(kTable[(triple >> 18) & 0x3Fu]);
        out.push_back(kTable[(triple >> 12) & 0x3Fu]);
        out.push_back((i + 1 < data.size()) ? kTable[(triple >> 6) & 0x3Fu] : '=');
        out.push_back((i + 2 < data.size()) ? kTable[triple & 0x3Fu] : '=');
    }
    return out;
}

void AppendBytes(std::vector<uint8_t>& buf, const void* ptr, size_t size) {
    const auto* bytes = static_cast<const uint8_t*>(ptr);
    buf.insert(buf.end(), bytes, bytes + size);
}

void TestBoneMapDetector() {
    const std::vector<std::string> metahuman = {
        "root", "pelvis", "spine_01", "spine_02", "spine_03", "spine_04", "spine_05",
        "neck_01", "head", "clavicle_l", "upperarm_l", "lowerarm_l", "hand_l",
        "thigh_l", "thigh_twist_01_l", "calf_l", "foot_l", "ball_l"
    };
    assert(cs::DetectBoneMapPreset(metahuman) == cs::BoneMapPreset::MetaHuman);
    assert(cs::IsMetaHumanSkeleton(metahuman));

    const auto mhMap = cs::BuildCanonicalBoneMapping(metahuman, cs::BoneMapPreset::MetaHuman);
    assert(mhMap[cs::J_Hips] == 1);        // pelvis
    assert(mhMap[cs::J_Spine01] == 2);     // spine_01
    assert(mhMap[cs::J_Spine02] == 3);     // spine_02
    assert(mhMap[cs::J_Chest] == 4);       // spine_03
    assert(mhMap[cs::J_Neck] == 7);        // neck_01
    assert(mhMap[cs::J_Head] == 8);        // head
    assert(mhMap[cs::J_Clavicle_L] == 9);  // clavicle_l
    assert(mhMap[cs::J_UpperArm_L] == 10); // upperarm_l
    assert(mhMap[cs::J_LowerArm_L] == 11); // lowerarm_l
    assert(mhMap[cs::J_Hand_L] == 12);     // hand_l
    assert(mhMap[cs::J_Thigh_L] == 13);    // thigh_l
    assert(mhMap[cs::J_Calf_L] == 15);     // calf_l
    assert(mhMap[cs::J_Foot_L] == 16);     // foot_l
    assert(mhMap[cs::J_Toe_L] == 17);      // ball_l

    const std::vector<std::string> ue5 = {
        "root", "pelvis", "spine_01", "spine_02", "spine_03",
        "neck_01", "head", "clavicle_l", "upperarm_l", "lowerarm_l", "hand_l",
        "thigh_l", "calf_l", "foot_l", "ball_l"
    };
    assert(cs::DetectBoneMapPreset(ue5) == cs::BoneMapPreset::UE5Mannequin);
    assert(!cs::IsMetaHumanSkeleton(ue5));

    const std::vector<std::string> mixamo = {
        "mixamorig:Hips", "mixamorig:Spine", "mixamorig:Spine1", "mixamorig:Spine2",
        "mixamorig:Neck", "mixamorig:Head", "mixamorig:LeftShoulder", "mixamorig:LeftArm",
        "mixamorig:LeftForeArm", "mixamorig:LeftHand", "mixamorig:LeftUpLeg",
        "mixamorig:LeftLeg", "mixamorig:LeftFoot", "mixamorig:LeftToeBase"
    };
    assert(cs::DetectBoneMapPreset(mixamo) == cs::BoneMapPreset::Mixamo);
    const auto mxMap = cs::BuildCanonicalBoneMapping(mixamo, cs::BoneMapPreset::Mixamo);
    assert(mxMap[cs::J_Hips] == 0);
    assert(mxMap[cs::J_UpperArm_L] == 7);

    const std::vector<std::string> cc4 = {
        "CC_Base_Hip", "CC_Base_Waist", "CC_Base_Spine01", "CC_Base_Spine02",
        "CC_Base_NeckTwist01", "CC_Base_Head", "CC_Base_L_Clavicle", "CC_Base_L_Upperarm",
        "CC_Base_L_Thigh", "CC_Base_L_Calf", "CC_Base_L_Foot", "CC_Base_L_ToeBase"
    };
    assert(cs::DetectBoneMapPreset(cc4) == cs::BoneMapPreset::CC4);

    const std::vector<std::string> rigify = {
        "DEF-spine", "DEF-spine.001", "DEF-spine.002", "DEF-spine.003",
        "DEF-spine.004", "DEF-spine.006", "DEF-shoulder.L", "DEF-upper_arm.L",
        "DEF-forearm.L", "DEF-hand.L", "DEF-thigh.L", "DEF-shin.L", "DEF-foot.L", "DEF-toe.L"
    };
    assert(cs::DetectBoneMapPreset(rigify) == cs::BoneMapPreset::Rigify);

    const std::vector<std::string> vrm = {
        "hips", "spine", "chest", "upperChest", "neck", "head",
        "leftShoulder", "leftUpperArm", "rightUpperLeg", "leftLowerLeg", "rightToes"
    };
    assert(cs::DetectBoneMapPreset(vrm) == cs::BoneMapPreset::VRM);
    const auto vrmMap = cs::BuildCanonicalBoneMapping(vrm, cs::BoneMapPreset::VRM);
    assert(vrmMap[cs::J_Hips] == 0);
    assert(vrmMap[cs::J_Spine02] == 2); // chest
    assert(vrmMap[cs::J_Chest] == 3);   // upperChest
}

void TestBvhLoader() {
    const auto tmpPath = (std::filesystem::temp_directory_path() / "cs_io_test.bvh").string();
    {
        std::ofstream out(tmpPath);
        assert(out.is_open());
        out <<
            "HIERARCHY\n"
            "ROOT Hips\n"
            "{\n"
            "    OFFSET 0.0 0.0 0.0\n"
            "    CHANNELS 6 Xposition Yposition Zposition Zrotation Xrotation Yrotation\n"
            "    JOINT Spine\n"
            "    {\n"
            "        OFFSET 0.0 10.0 0.0\n"
            "        CHANNELS 3 Zrotation Xrotation Yrotation\n"
            "        JOINT Head\n"
            "        {\n"
            "            OFFSET 0.0 5.0 0.0\n"
            "            CHANNELS 3 Zrotation Xrotation Yrotation\n"
            "            End Site\n"
            "            {\n"
            "                OFFSET 0.0 2.0 0.0\n"
            "            }\n"
            "        }\n"
            "    }\n"
            "}\n"
            "MOTION\n"
            "Frames: 3\n"
            "Frame Time: 0.0333333\n"
            "0.0 1.0 0.0  0.0 0.0 0.0  0.0 0.0 0.0  0.0 0.0 0.0\n"
            "0.0 2.0 0.0  0.0 0.0 0.0  0.0 0.0 0.0  0.0 0.0 0.0\n"
            "0.0 2.0 0.0  90.0 0.0 0.0  0.0 0.0 0.0  0.0 0.0 0.0\n";
    }

    cs::ImportedClip clip;
    std::string err;
    const bool ok = cs::LoadBvhClip(tmpPath, clip, err);
    assert(ok && err.empty());
    assert(clip.frameCount == 3);
    assert(clip.jointNames.size() == 3);
    assert(clip.jointPositions.size() == 9);
    assert(Approx(clip.fps, 30.0f, 0.1f));

    // Frame 0: Hips y=1, Spine y=11, Head y=16
    assert(Approx(clip.jointPositions[0].y, 1.0f));
    assert(Approx(clip.jointPositions[1].y, 11.0f));
    assert(Approx(clip.jointPositions[2].y, 16.0f));

    // Frame 1: Hips y=2, Spine y=12, Head y=17
    assert(Approx(clip.jointPositions[3].y, 2.0f));
    assert(Approx(clip.jointPositions[4].y, 12.0f));
    assert(Approx(clip.jointPositions[5].y, 17.0f));

    // Frame 2: Hips rotated +90 deg around Z -> Spine offset (0,10,0) becomes (-10,0,0) + (0,2,0)
    assert(Approx(clip.jointPositions[6].y, 2.0f));
    assert(Approx(clip.jointPositions[7].x, -10.0f));
    assert(Approx(clip.jointPositions[7].y, 2.0f));
    assert(Approx(clip.jointPositions[8].x, -15.0f));
    assert(Approx(clip.jointPositions[8].y, 2.0f));

    // Also verify LoadCharacterAsset dispatch for .bvh
    cs::ImportedCharacter bvhChar;
    assert(cs::LoadCharacterAsset(tmpPath, bvhChar, err));
    assert(bvhChar.bones.size() == 3);
    assert(bvhChar.clips.size() == 1);

    std::filesystem::remove(tmpPath);
}

void TestGltfLoader() {
    // Build a binary buffer: 3 float3 positions (36 bytes) + 3 uint16 indices (6 bytes)
    // Triangle height = 10.0m spanning Y=[2.0, 12.0] -> should normalize to Y=[0.0, 1.78]
    const float positions[9] = {
        -2.0f,  2.0f, 0.0f,
         2.0f,  2.0f, 0.0f,
         0.0f, 12.0f, 0.0f
    };
    const uint16_t indices[3] = {0, 1, 2};

    std::vector<uint8_t> bin;
    AppendBytes(bin, positions, sizeof(positions)); // offset 0, len 36
    AppendBytes(bin, indices, sizeof(indices));     // offset 36, len 6
    const std::string b64 = Base64Encode(bin);

    const auto tmpPath = (std::filesystem::temp_directory_path() / "cs_io_test.gltf").string();
    {
        std::ofstream out(tmpPath);
        assert(out.is_open());
        out << "{\n"
            << "  \"asset\": { \"version\": \"2.0\" },\n"
            << "  \"scene\": 0,\n"
            << "  \"scenes\": [{ \"nodes\": [0] }],\n"
            << "  \"nodes\": [{ \"name\": \"TestTri\", \"mesh\": 0 }],\n"
            << "  \"materials\": [{\n"
            << "    \"name\": \"StoneMat\",\n"
            << "    \"pbrMetallicRoughness\": {\n"
            << "      \"baseColorFactor\": [0.8, 0.4, 0.2, 1.0],\n"
            << "      \"metallicFactor\": 0.25,\n"
            << "      \"roughnessFactor\": 0.55\n"
            << "    }\n"
            << "  }],\n"
            << "  \"meshes\": [{\n"
            << "    \"name\": \"TriMesh\",\n"
            << "    \"primitives\": [{\n"
            << "      \"attributes\": { \"POSITION\": 0 },\n"
            << "      \"indices\": 1,\n"
            << "      \"material\": 0\n"
            << "    }]\n"
            << "  }],\n"
            << "  \"buffers\": [{\n"
            << "    \"byteLength\": " << bin.size() << ",\n"
            << "    \"uri\": \"data:application/octet-stream;base64," << b64 << "\"\n"
            << "  }],\n"
            << "  \"bufferViews\": [\n"
            << "    { \"buffer\": 0, \"byteOffset\": 0, \"byteLength\": 36, \"target\": 34962 },\n"
            << "    { \"buffer\": 0, \"byteOffset\": 36, \"byteLength\": 6, \"target\": 34963 }\n"
            << "  ],\n"
            << "  \"accessors\": [\n"
            << "    {\n"
            << "      \"bufferView\": 0, \"componentType\": 5126, \"count\": 3, \"type\": \"VEC3\",\n"
            << "      \"min\": [-2.0, 2.0, 0.0], \"max\": [2.0, 12.0, 0.0]\n"
            << "    },\n"
            << "    {\n"
            << "      \"bufferView\": 1, \"componentType\": 5123, \"count\": 3, \"type\": \"SCALAR\"\n"
            << "    }\n"
            << "  ]\n"
            << "}\n";
    }

    cs::ImportedCharacter ch;
    std::string err;
    const bool ok = cs::LoadCharacterAsset(tmpPath, ch, err);
    assert(ok && err.empty());
    assert(ch.submeshes.size() == 1);
    assert(ch.materials.size() == 1);
    assert(ch.mergedMesh.vertices.size() == 3);
    assert(ch.mergedMesh.indices.size() == 3);

    float minY = FLT_MAX;
    float maxY = -FLT_MAX;
    for (const auto& v : ch.mergedMesh.vertices) {
        minY = std::min(minY, v.pos.y);
        maxY = std::max(maxY, v.pos.y);
        assert(Approx(v.color.x, 0.8f));
        assert(Approx(v.metallic, 0.25f));
        assert(Approx(v.roughness, 0.55f));
        assert(Approx(v.normal.z, 1.0f));
    }
    assert(Approx(minY, 0.0f));
    assert(Approx(maxY, 1.78f));

    // Verify unsupported extension fails cleanly
    cs::ImportedCharacter bad;
    std::string badErr;
    assert(!cs::LoadCharacterAsset("nonexistent.xyz", bad, badErr));
    assert(!badErr.empty());

    std::filesystem::remove(tmpPath);
}

void TestHairMaterialHeuristic() {
    assert(cs::IsLikelyHairMaterialName("MI_Hair_Cards"));
    assert(cs::IsLikelyHairMaterialName("Eyelash_Mat"));
    assert(cs::IsLikelyHairMaterialName("Eyebrow_Alpha"));
    assert(cs::IsLikelyHairMaterialName("Beard_01"));
    assert(!cs::IsLikelyHairMaterialName("MI_Head_Skin"));
    assert(!cs::IsLikelyHairMaterialName("Armor_Chest"));
}

} // namespace

int main() {
    TestBoneMapDetector();
    TestBvhLoader();
    TestGltfLoader();
    TestHairMaterialHeuristic();
    std::puts("[io_tests] All tests passed.");
    return 0;
}
