#pragma once

#include "Math.h"

#include <array>
#include <string>
#include <vector>

namespace cs {

enum class WorkspaceMode : int {
    Import = 0,
    Rig = 1,
    Animate = 2,
    MotionMatch = 3,
    Export = 4
};

enum class RenderMode : int {
    Raster = 0,
    HybridRTX = 1,
    PathTrace = 2
};

enum class ShadingMode : int {
    Lit = 0,
    Albedo = 1,
    Roughness = 2,
    Normal = 3,
    Wireframe = 4,
    Bones = 5,
    WeightWash = 6
};

enum class ToneMapper : int {
    AgX = 0,
    ACES = 1,
    Neutral = 2
};

enum class PosePreset : int {
    Hero = 0,
    APose = 1,
    TPose = 2,
    Squat = 3
};

enum class LightingPreset : int {
    StudioSoftbox = 0,
    HeroDramatic = 1,
    Overcast = 2
};

enum class BoneMapPreset : int {
    MetaHuman = 0,
    UE5Mannequin = 1,
    Mixamo = 2,
    CC4 = 3,
    Rigify = 4,
    VRM = 5
};

enum class BindSolver : int {
    VoxelGeodesic = 0,
    BBW = 1,
    Heat = 2
};

struct SkyLightPin {
    const char* name = "";
    float u = 0.5f;
    float v = 0.3f;
    Vec3 color{1.0f, 1.0f, 1.0f};
    float intensity = 1.0f;
};

struct StudioState {
    // Workspace & Viewport (matches reference default state)
    WorkspaceMode mode = WorkspaceMode::Rig;
    RenderMode renderMode = RenderMode::PathTrace;
    ShadingMode shadingMode = ShadingMode::Lit;
    LightingPreset lightingPreset = LightingPreset::StudioSoftbox;
    ToneMapper toneMapper = ToneMapper::AgX;
    bool uiVisible = true;
    bool showGrid = true;
    bool showSkeleton = false;
    bool turntable = false;

    // Outliner state
    bool outlinerExpanded = true;
    bool materialExpanded = true;
    bool skyCamExpanded = true;
    bool heroNodeOpen = true;
    bool floorNodeOpen = false;
    int selectedOutlinerItem = 0; // 0 Character_Hero

    // Camera (Orbit)
    float camYaw = 0.08f;
    float camPitch = 0.08f;
    float camDist = 4.65f;
    float camTargetY = 0.90f;
    float focalLengthMm = 50.0f;
    float apertureFStop = 2.8f;

    // Sky & Post-FX toggles (matches reference defaults)
    float skyRotationDeg = 22.0f;
    float exposureEv = 0.15f;
    float vignette = 0.28f;
    bool ssaoEnabled = true;
    bool ssrEnabled = true;
    bool bloomEnabled = true;
    bool dofEnabled = true;
    bool agxEnabled = true;
    std::array<SkyLightPin, 3> lights = {{
        {"Key",  0.27f, 0.32f, {0.98f, 0.72f, 0.32f}, 3.20f},
        {"Rim",  0.76f, 0.43f, {0.30f, 0.68f, 0.98f}, 2.60f},
        {"Fill", 0.54f, 0.70f, {0.86f, 0.88f, 0.92f}, 0.95f},
    }};
    int ptAccumSamples = 256;

    // Material Inspector (exact 6 sliders from reference)
    float matMetallic = 0.44f;
    float matRoughness = 0.62f;
    float matClearcoat = 0.18f;
    float matSheen = 0.44f;
    float matAnisotropy = 0.38f;
    float matSkinSSS = 0.34f;

    // Rig & Skinning
    BoneMapPreset boneMapPreset = BoneMapPreset::MetaHuman;
    BindSolver bindSolver = BindSolver::VoxelGeodesic;
    bool dqsEnabled = true;
    bool symmetryX = true;
    bool twistBones = true;
    int selectedJointIndex = 8; // UpperArm_L
    bool ikLegEnabled = true;
    bool ikArmEnabled = true;
    bool footGroundLock = true;
    bool lookAtAim = false;

    // Animation & Motion Matching
    PosePreset posePreset = PosePreset::Hero;
    bool playing = true;
    float animTime = 0.0f;
    float timelineScrub = 0.22f;
    float steerX = 0.28f;
    float steerZ = 0.95f;
    float weightTrajPos = 1.00f;
    float weightTrajDir = 0.85f;
    float weightFootPos = 0.75f;
    float inertializeBlendSec = 0.22f;
    bool showTrajectory = true;
    bool showFootContacts = true;

    // Asset status
    std::string loadedAssetName = "Character_Hero";
    std::string loadedAssetPath;
    bool useImportedMesh = false;
    bool exportRiggedGlb = true;
    bool exportRetargetedClips = true;
    bool exportMmdbBinary = true;
    bool exportRuntimeHeader = true;

    // Notifications
    std::string statusToast;
    float statusToastTimer = 0.0f;

    void PushToast(const std::string& msg, float seconds = 2.4f) {
        statusToast = msg;
        statusToastTimer = seconds;
    }

    void ApplyLightingPreset(LightingPreset preset) {
        lightingPreset = preset;
        if (preset == LightingPreset::StudioSoftbox) {
            lights[0] = {"Key",  0.27f, 0.32f, {0.98f, 0.72f, 0.32f}, 3.20f};
            lights[1] = {"Rim",  0.76f, 0.43f, {0.30f, 0.68f, 0.98f}, 2.60f};
            lights[2] = {"Fill", 0.54f, 0.70f, {0.86f, 0.88f, 0.92f}, 0.95f};
            exposureEv = 0.15f;
        } else if (preset == LightingPreset::HeroDramatic) {
            lights[0] = {"Key",  0.18f, 0.24f, {1.00f, 0.74f, 0.44f}, 4.30f};
            lights[1] = {"Rim",  0.80f, 0.28f, {0.28f, 0.62f, 0.98f}, 3.40f};
            lights[2] = {"Fill", 0.50f, 0.68f, {0.50f, 0.56f, 0.68f}, 0.35f};
            exposureEv = 0.05f;
        } else {
            lights[0] = {"Key",  0.34f, 0.20f, {0.94f, 0.96f, 1.00f}, 2.30f};
            lights[1] = {"Rim",  0.72f, 0.36f, {0.86f, 0.90f, 0.98f}, 1.50f};
            lights[2] = {"Fill", 0.50f, 0.55f, {0.88f, 0.90f, 0.94f}, 1.40f};
            exposureEv = 0.28f;
        }
        ptAccumSamples = 0;
    }

    float VerticalFovRadians() const {
        return 2.0f * std::atan(24.0f / (2.0f * Clamp(focalLengthMm, 18.0f, 200.0f)));
    }
};

struct Vertex {
    Vec3 pos;
    Vec3 normal;
    Vec3 color;
    Vec2 uv{0.0f, 0.0f};
    float roughness = 0.45f;
    float metallic = 0.15f;
    float materialId = 0.0f;
    float weight = 0.0f;
};

struct MeshData {
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    void Clear() { vertices.clear(); indices.clear(); }
    bool Empty() const { return vertices.empty() || indices.empty(); }
};

struct LineVertex {
    Vec3 pos;
    Vec4 color;
};

} // namespace cs
