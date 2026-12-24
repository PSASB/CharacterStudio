#pragma once

#include "Math.h"

#include <array>
#include <string>
#include <vector>

namespace cs {

enum class WorkspaceMode : int {
    Look = 0,
    Rig = 1,
    Motion = 2,
    Export = 3
};

enum class RenderMode : int {
    HybridRT = 0,
    PathTracePreview = 1
};

enum class ShadingMode : int {
    Lit = 0,
    Albedo = 1,
    Roughness = 2,
    Normal = 3,
    Wireframe = 4,
    WeightWash = 5
};

enum class ToneMapper : int {
    AgX = 0,
    ACES = 1,
    Neutral = 2
};

enum class PosePreset : int {
    Still = 0,
    APose = 1,
    TPose = 2,
    Squat = 3,
    Stride = 4
};

enum class LightingPreset : int {
    StudioSoftbox = 0,
    Chiaroscuro = 1,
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
    float u = 0.5f; // [0..1] azimuth on unwrapped dome
    float v = 0.3f; // [0..1] elevation (0 top, 1 bottom)
    Vec3 color{1.0f, 1.0f, 1.0f};
    float intensity = 1.0f;
};

struct StudioState {
    // Workspace & Viewport
    WorkspaceMode mode = WorkspaceMode::Look;
    RenderMode renderMode = RenderMode::HybridRT;
    ShadingMode shadingMode = ShadingMode::Lit;
    LightingPreset lightingPreset = LightingPreset::StudioSoftbox;
    ToneMapper toneMapper = ToneMapper::AgX;
    bool uiVisible = true;
    bool showGrid = true;
    bool showSkeleton = false;
    bool turntable = false;

    // Camera (Orbit) — framed cleanly head-to-toe with room for floor trajectory ribbon
    float camYaw = 0.56f;
    float camPitch = 0.18f;
    float camDist = 5.10f;
    float camTargetY = 0.88f;
    float focalLengthMm = 50.0f;
    float apertureFStop = 2.8f;
    bool dofEnabled = true;

    // Sky & Post-FX
    float skyRotationDeg = 28.0f;
    float exposureEv = 0.25f;
    float vignette = 0.36f;
    std::array<SkyLightPin, 3> lights = {{
        {"Key",  0.24f, 0.26f, {1.00f, 0.90f, 0.78f}, 3.10f},
        {"Rim",  0.76f, 0.22f, {0.72f, 0.82f, 0.98f}, 2.40f},
        {"Fill", 0.52f, 0.45f, {0.82f, 0.84f, 0.90f}, 0.85f},
    }};
    int ptAccumSamples = 0;

    // Material Look-Dev
    float matMetallic = 0.28f;
    float matRoughness = 0.42f;
    float matClearcoat = 0.45f;
    float matSheen = 0.38f;
    float matSkinSSS = 0.52f;

    // Rig & Skinning
    BoneMapPreset boneMapPreset = BoneMapPreset::MetaHuman;
    BindSolver bindSolver = BindSolver::VoxelGeodesic;
    bool dqsEnabled = true;
    bool symmetryX = true;
    bool twistBones = true;
    int selectedJointIndex = 8; // UpperArm_L
    int weightBrushTool = 0;    // 0 Paint, 1 Smooth, 2 Mirror, 3 Normalize
    float brushRadius = 0.16f;
    float brushStrength = 0.65f;
    bool ikLegEnabled = true;
    bool ikArmEnabled = true;
    bool footGroundLock = true;
    bool lookAtAim = false;

    // Animation & Motion Matching
    PosePreset posePreset = PosePreset::Still;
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
    int selectedClipIndex = 2;

    // Export / Imported Asset Status
    std::string loadedAssetName = "Procedural_Studio_Figure";
    std::string loadedAssetPath;
    bool useImportedMesh = false;
    bool exportRiggedGlb = true;
    bool exportRetargetedClips = true;
    bool exportMmdbBinary = true;
    bool exportRuntimeHeader = true;

    // Notifications
    std::string statusToast;
    float statusToastTimer = 0.0f;

    void PushToast(const std::string& msg, float seconds = 2.6f) {
        statusToast = msg;
        statusToastTimer = seconds;
    }

    void ApplyLightingPreset(LightingPreset preset) {
        lightingPreset = preset;
        if (preset == LightingPreset::StudioSoftbox) {
            lights[0] = {"Key",  0.24f, 0.26f, {1.00f, 0.90f, 0.78f}, 3.10f};
            lights[1] = {"Rim",  0.76f, 0.22f, {0.72f, 0.82f, 0.98f}, 2.40f};
            lights[2] = {"Fill", 0.52f, 0.45f, {0.82f, 0.84f, 0.90f}, 0.85f};
            exposureEv = 0.25f;
        } else if (preset == LightingPreset::Chiaroscuro) {
            lights[0] = {"Key",  0.18f, 0.20f, {1.00f, 0.82f, 0.62f}, 4.20f};
            lights[1] = {"Rim",  0.80f, 0.18f, {0.58f, 0.74f, 0.98f}, 3.20f};
            lights[2] = {"Fill", 0.50f, 0.52f, {0.55f, 0.58f, 0.66f}, 0.28f};
            exposureEv = 0.10f;
        } else {
            lights[0] = {"Key",  0.34f, 0.16f, {0.94f, 0.96f, 1.00f}, 2.20f};
            lights[1] = {"Rim",  0.70f, 0.30f, {0.88f, 0.92f, 0.98f}, 1.40f};
            lights[2] = {"Fill", 0.48f, 0.38f, {0.90f, 0.92f, 0.95f}, 1.35f};
            exposureEv = 0.30f;
        }
        ptAccumSamples = 0;
    }

    float VerticalFovRadians() const {
        // 35mm full-frame vertical sensor height = 24mm
        return 2.0f * std::atan(24.0f / (2.0f * Clamp(focalLengthMm, 18.0f, 200.0f)));
    }
};

struct Vertex {
    Vec3 pos;
    Vec3 normal;
    Vec3 color;
    float roughness = 0.45f;
    float metallic = 0.15f;
    float materialId = 0.0f; // 0 armor, 1 suit, 2 metal, 3 skin
    float weight = 0.0f;     // Selected-joint weight wash [0..1]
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
