#include "StudioUI.h"
#include "../motion_matching/Trajectory.h"
#include "../rig/Skeleton.h"

#include <imgui.h>
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace cs {

static const ImVec4 kWhite(1.00f, 1.00f, 1.00f, 1.00f);
static const ImVec4 kSilver(0.68f, 0.68f, 0.70f, 1.00f);
static const ImVec4 kDim(0.46f, 0.46f, 0.48f, 1.00f);

// Draws real GPU-blurred frosted glass directly behind the current ImGui window bounds
static void DrawGlassWindowBackdrop(void* blurredTexId, float rounding, float tintAlpha = 0.44f) {
    ImDrawList* bg = ImGui::GetBackgroundDrawList();
    const ImVec2 p0 = ImGui::GetWindowPos();
    const ImVec2 sz = ImGui::GetWindowSize();
    const ImVec2 p1(p0.x + sz.x, p0.y + sz.y);
    const ImVec2 disp = ImGui::GetIO().DisplaySize;

    // Soft ambient shadow beneath glass panel
    bg->AddRectFilled(ImVec2(p0.x, p0.y + 4.0f), ImVec2(p1.x, p1.y + 6.0f), IM_COL32(0, 0, 0, 80), rounding);

    // Real blurred 3D viewport pixels behind the glass
    if (blurredTexId && disp.x > 1.0f && disp.y > 1.0f) {
        const ImVec2 uv0(Clamp(p0.x / disp.x, 0.0f, 1.0f), Clamp(p0.y / disp.y, 0.0f, 1.0f));
        const ImVec2 uv1(Clamp(p1.x / disp.x, 0.0f, 1.0f), Clamp(p1.y / disp.y, 0.0f, 1.0f));
        bg->AddImageRounded(reinterpret_cast<ImTextureID>(blurredTexId), p0, p1, uv0, uv1,
                            IM_COL32(255, 255, 255, 255), rounding);
    }

    // Cool-neutral dark glass tint + crisp top specular sheen
    const int a = static_cast<int>(Clamp(tintAlpha, 0.0f, 1.0f) * 255.0f);
    bg->AddRectFilled(p0, p1, IM_COL32(10, 10, 11, a), rounding);
    bg->AddRectFilledMultiColor(
        ImVec2(p0.x + 1.0f, p0.y + 1.0f), ImVec2(p1.x - 1.0f, p0.y + std::min(sz.y * 0.48f, 38.0f)),
        IM_COL32(255, 255, 255, 24), IM_COL32(255, 255, 255, 24),
        IM_COL32(255, 255, 255, 0),  IM_COL32(255, 255, 255, 0));

    // Crisp 1px liquid-glass rim border
    bg->AddRect(p0, p1, IM_COL32(255, 255, 255, 46), rounding, 0, 1.0f);
}

static bool GlassTab(const char* label, bool active) {
    ImGui::PushStyleColor(ImGuiCol_Button, active ? ImVec4(1.0f, 1.0f, 1.0f, 0.16f) : ImVec4(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, active ? ImVec4(1.0f, 1.0f, 1.0f, 0.20f) : ImVec4(1, 1, 1, 0.08f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(1, 1, 1, 0.24f));
    ImGui::PushStyleColor(ImGuiCol_Text, active ? kWhite : kSilver);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 13.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(14.0f, 5.0f));
    const bool clicked = ImGui::Button(label);
    if (active) {
        const ImVec2 mn = ImGui::GetItemRectMin();
        const ImVec2 mx = ImGui::GetItemRectMax();
        ImGui::GetWindowDrawList()->AddRect(mn, mx, IM_COL32(255, 255, 255, 76), 13.0f, 0, 1.0f);
    }
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(4);
    return clicked;
}

static bool GlassPill(const char* label, bool active, float width = 0.0f) {
    if (active) {
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(1.0f, 1.0f, 1.0f, 0.92f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(1.0f, 1.0f, 1.0f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.05f, 0.05f, 0.06f, 1.0f));
    } else {
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(1.0f, 1.0f, 1.0f, 0.07f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(1.0f, 1.0f, 1.0f, 0.14f));
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.88f, 0.88f, 0.90f, 1.0f));
    }
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 10.0f);
    const bool clicked = ImGui::Button(label, ImVec2(width, 0.0f));
    if (!active) {
        const ImVec2 mn = ImGui::GetItemRectMin();
        const ImVec2 mx = ImGui::GetItemRectMax();
        ImGui::GetWindowDrawList()->AddRect(mn, mx, IM_COL32(255, 255, 255, 28), 10.0f, 0, 1.0f);
    }
    ImGui::PopStyleVar();
    ImGui::PopStyleColor(3);
    return clicked;
}

static bool MinimalSlider(const char* id, const char* label, float* value, float minV, float maxV, const char* fmt) {
    ImGui::PushStyleColor(ImGuiCol_Text, kSilver);
    ImGui::TextUnformatted(label);
    ImGui::PopStyleColor();
    char buf[48];
    std::snprintf(buf, sizeof(buf), fmt, *value);
    const float tw = ImGui::CalcTextSize(buf).x;
    ImGui::SameLine(ImGui::GetContentRegionMax().x - tw);
    ImGui::TextColored(kWhite, "%s", buf);

    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(0.0f, 1.5f));
    ImGui::PushStyleVar(ImGuiStyleVar_GrabMinSize, 7.0f);
    ImGui::SetNextItemWidth(-1);
    const bool changed = ImGui::SliderFloat(id, value, minV, maxV, "");
    ImGui::PopStyleVar(2);
    return changed;
}

static void DrawHdriSkyDome(StudioState& state) {
    ImVec2 avail = ImGui::GetContentRegionAvail();
    const float w = std::max(140.0f, avail.x);
    const float h = 62.0f;
    const ImVec2 p0 = ImGui::GetCursorScreenPos();
    const ImVec2 p1(p0.x + w, p0.y + h);

    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilledMultiColor(p0, p1,
        IM_COL32(42, 42, 44, 210), IM_COL32(58, 58, 62, 210),
        IM_COL32(10, 10, 11, 220), IM_COL32(14, 14, 15, 220));
    const float hy = p0.y + h * 0.56f;
    dl->AddLine(ImVec2(p0.x, hy), ImVec2(p1.x, hy), IM_COL32(255, 255, 255, 36));
    dl->AddRect(p0, p1, IM_COL32(255, 255, 255, 42), 8.0f);

    static int activePin = -1;
    ImGui::InvisibleButton("hdri_dome", ImVec2(w, h));
    const ImVec2 mouse = ImGui::GetIO().MousePos;

    if (ImGui::IsItemActive() && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        float bestD = 18.0f;
        activePin = -1;
        for (int i = 0; i < 3; ++i) {
            const ImVec2 lp(p0.x + state.lights[i].u * w, p0.y + state.lights[i].v * h);
            const float dx = mouse.x - lp.x, dy = mouse.y - lp.y;
            const float d = std::sqrt(dx * dx + dy * dy);
            if (d < bestD) { bestD = d; activePin = i; }
        }
    }
    if (activePin >= 0 && ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
        state.lights[activePin].u = Clamp((mouse.x - p0.x) / w, 0.05f, 0.95f);
        state.lights[activePin].v = Clamp((mouse.y - p0.y) / h, 0.10f, 0.85f);
        state.ptAccumSamples = 0;
    } else if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
        activePin = -1;
    }

    for (int i = 0; i < 3; ++i) {
        const auto& L = state.lights[i];
        const ImVec2 lp(p0.x + L.u * w, p0.y + L.v * h);
        const int brightness = static_cast<int>(Clamp(L.intensity / 3.5f, 0.45f, 1.0f) * 255.0f);
        dl->AddCircleFilled(lp, 10.5f, IM_COL32(255, 255, 255, 36));
        dl->AddCircleFilled(lp, 4.6f, IM_COL32(brightness, brightness, brightness, 255));
        dl->AddCircle(lp, 5.8f, IM_COL32(255, 255, 255, 200), 16, 1.0f);
    }
}

static void SectionLabel(const char* txt) {
    ImGui::Spacing();
    ImGui::PushStyleColor(ImGuiCol_Text, kDim);
    ImGui::TextUnformatted(txt);
    ImGui::PopStyleColor();
}

void DrawArtisticStudioUI(StudioState& state, const Pose& pose, float fps, void* blurredBackdropTexId, const UiCallbacks& cb) {
    const ImGuiIO& io = ImGui::GetIO();
    const float W = io.DisplaySize.x;
    const float H = io.DisplaySize.y;
    const ImGuiWindowFlags floatFlags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                                        ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize;

    if (!state.uiVisible) {
        ImGui::SetNextWindowPos(ImVec2(18, H - 38));
        if (ImGui::Begin("##hidden_hint", nullptr, floatFlags | ImGuiWindowFlags_NoInputs)) {
            ImGui::TextDisabled("H: Show UI   F12: Capture");
        }
        ImGui::End();
        return;
    }

    // 1. Top-Left Minimal Wordmark
    ImGui::SetNextWindowPos(ImVec2(20, 16));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(4, 4));
    if (ImGui::Begin("##wordmark", nullptr, floatFlags | ImGuiWindowFlags_NoInputs)) {
        ImGui::TextColored(kWhite, "CharacterStudio");
        ImGui::SameLine(0, 8);
        ImGui::TextColored(kDim, "M0");
    }
    ImGui::End();
    ImGui::PopStyleVar();

    // 2. Top-Center Liquid-Glass Workspace Pill (Look · Rig · Motion · Export)
    ImGui::SetNextWindowPos(ImVec2(W * 0.5f, 12), ImGuiCond_Always, ImVec2(0.5f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(6, 5));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 20.0f);
    if (ImGui::Begin("##top_tabs", nullptr, floatFlags)) {
        DrawGlassWindowBackdrop(blurredBackdropTexId, 20.0f, 0.46f);
        if (GlassTab("Look", state.mode == WorkspaceMode::Look)) {
            state.mode = WorkspaceMode::Look;
            if (state.shadingMode == ShadingMode::WeightWash) state.shadingMode = ShadingMode::Lit;
        }
        ImGui::SameLine(0, 4);
        if (GlassTab("Rig", state.mode == WorkspaceMode::Rig)) {
            state.mode = WorkspaceMode::Rig;
            state.shadingMode = ShadingMode::WeightWash;
        }
        ImGui::SameLine(0, 4);
        if (GlassTab("Motion", state.mode == WorkspaceMode::Motion)) {
            state.mode = WorkspaceMode::Motion;
            if (state.shadingMode == ShadingMode::WeightWash) state.shadingMode = ShadingMode::Lit;
        }
        ImGui::SameLine(0, 4);
        if (GlassTab("Export", state.mode == WorkspaceMode::Export)) {
            state.mode = WorkspaceMode::Export;
            if (state.shadingMode == ShadingMode::WeightWash) state.shadingMode = ShadingMode::Lit;
        }
    }
    ImGui::End();
    ImGui::PopStyleVar(2);

    // 3. Top-Right Frosted-Glass RT | PT & Capture Pill
    ImGui::SetNextWindowPos(ImVec2(W - 18, 12), ImGuiCond_Always, ImVec2(1.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(7, 5));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 20.0f);
    if (ImGui::Begin("##top_right", nullptr, floatFlags)) {
        DrawGlassWindowBackdrop(blurredBackdropTexId, 20.0f, 0.46f);
        if (GlassPill("RT", state.renderMode == RenderMode::HybridRT)) {
            state.renderMode = RenderMode::HybridRT;
        }
        ImGui::SameLine(0, 4);
        if (GlassPill("PT", state.renderMode == RenderMode::PathTracePreview)) {
            state.renderMode = RenderMode::PathTracePreview;
            state.ptAccumSamples = 0;
        }
        ImGui::SameLine(0, 10);
        char stat[48];
        if (state.renderMode == RenderMode::PathTracePreview) {
            std::snprintf(stat, sizeof(stat), "%d spp", state.ptAccumSamples);
        } else {
            std::snprintf(stat, sizeof(stat), "%.0f fps", fps);
        }
        ImGui::TextColored(kSilver, "%s", stat);
        ImGui::SameLine(0, 10);
        if (GlassPill("Capture", false)) {
            if (cb.onCaptureScreenshot) cb.onCaptureScreenshot();
        }
    }
    ImGui::End();
    ImGui::PopStyleVar(2);

    // 4. Right Edge Frosted-Glass Inspector Strip
    const float stripW = 228.0f;
    ImGui::SetNextWindowPos(ImVec2(W - 18, 60), ImGuiCond_Always, ImVec2(1.0f, 0.0f));
    ImGui::SetNextWindowSizeConstraints(ImVec2(stripW, 80.0f), ImVec2(stripW, H - 84.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(13, 11));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(7, 3.8f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 16.0f);
    if (ImGui::Begin("##inspector_strip", nullptr, floatFlags)) {
        DrawGlassWindowBackdrop(blurredBackdropTexId, 16.0f, 0.48f);

        if (state.mode == WorkspaceMode::Look) {
            ImGui::TextColored(kWhite, "Sky & Lens");
            ImGui::SameLine(stripW - 72.0f);
            if (GlassPill("Import", false)) {
                if (cb.onImportObj) cb.onImportObj();
            }

            DrawHdriSkyDome(state);
            if (MinimalSlider("##skyrot", "Sky Rotation", &state.skyRotationDeg, 0.0f, 360.0f, "%.0f°")) state.ptAccumSamples = 0;
            if (MinimalSlider("##exp", "Exposure", &state.exposureEv, -1.5f, 1.5f, "%+.2f EV")) state.ptAccumSamples = 0;
            MinimalSlider("##lens", "Focal Length", &state.focalLengthMm, 24.0f, 135.0f, "%.0f mm");
            MinimalSlider("##ap", "Aperture", &state.apertureFStop, 1.4f, 11.0f, "f/%.1f");

            if (GlassPill("Studio", state.lightingPreset == LightingPreset::StudioSoftbox, 61)) state.ApplyLightingPreset(LightingPreset::StudioSoftbox);
            ImGui::SameLine(0, 4);
            if (GlassPill("Dramatic", state.lightingPreset == LightingPreset::Chiaroscuro, 67)) state.ApplyLightingPreset(LightingPreset::Chiaroscuro);
            ImGui::SameLine(0, 4);
            if (GlassPill("Soft", state.lightingPreset == LightingPreset::Overcast, 56)) state.ApplyLightingPreset(LightingPreset::Overcast);

            SectionLabel("Tone & Pass");
            const char* tones[] = {"AgX", "ACES", "Neutral"};
            int tm = static_cast<int>(state.toneMapper);
            ImGui::SetNextItemWidth(92.0f);
            if (ImGui::Combo("##tm", &tm, tones, 3)) state.toneMapper = static_cast<ToneMapper>(tm);
            ImGui::SameLine(0, 6);
            const char* shades[] = {"Lit", "Albedo", "Rough", "Normal", "Wire"};
            int sm = std::min(static_cast<int>(state.shadingMode), 4);
            ImGui::SetNextItemWidth(-1);
            if (ImGui::Combo("##sh", &sm, shades, 5)) state.shadingMode = static_cast<ShadingMode>(sm);

            SectionLabel("Surface");
            MinimalSlider("##rough", "Roughness", &state.matRoughness, 0.08f, 0.96f, "%.2f");
            MinimalSlider("##metal", "Metallic", &state.matMetallic, 0.0f, 1.0f, "%.2f");
            MinimalSlider("##coat", "Clearcoat", &state.matClearcoat, 0.0f, 1.0f, "%.2f");
            MinimalSlider("##sheen", "Cloth Sheen", &state.matSheen, 0.0f, 1.0f, "%.2f");
            MinimalSlider("##sss", "Skin Subsurface", &state.matSkinSSS, 0.0f, 1.0f, "%.2f");

            ImGui::Spacing();
            ImGui::Checkbox("Turntable", &state.turntable);
            ImGui::SameLine(0, 18);
            ImGui::Checkbox("Grid", &state.showGrid);
            ImGui::Checkbox("Bones", &state.showSkeleton);
            ImGui::SameLine(0, 38);
            ImGui::Checkbox("Vignette", &state.dofEnabled);
        } else if (state.mode == WorkspaceMode::Rig) {
            ImGui::TextColored(kWhite, "Rig & Skin");
            SectionLabel("Bone-Map Preset");
            const char* presets[] = {"MetaHuman", "UE5 Mannequin", "Mixamo", "CC4", "Rigify", "VRM 1.0"};
            int bp = static_cast<int>(state.boneMapPreset);
            ImGui::SetNextItemWidth(-1);
            if (ImGui::Combo("##bp", &bp, presets, 6)) {
                state.boneMapPreset = static_cast<BoneMapPreset>(bp);
                state.PushToast(std::string("Preset: ") + GetBoneMapPresetLabel(bp));
            }

            SectionLabel("Binding Solver");
            if (GlassPill("Voxel", state.bindSolver == BindSolver::VoxelGeodesic, 62)) state.bindSolver = BindSolver::VoxelGeodesic;
            ImGui::SameLine(0, 4);
            if (GlassPill("BBW", state.bindSolver == BindSolver::BBW, 60)) state.bindSolver = BindSolver::BBW;
            ImGui::SameLine(0, 4);
            if (GlassPill("Heat", state.bindSolver == BindSolver::Heat, 60)) state.bindSolver = BindSolver::Heat;

            ImGui::Checkbox("Dual-Quat Skinning", &state.dqsEnabled);
            bool washOn = (state.shadingMode == ShadingMode::WeightWash);
            if (ImGui::Checkbox("Weight Wash View", &washOn)) {
                state.shadingMode = washOn ? ShadingMode::WeightWash : ShadingMode::Lit;
            }
            ImGui::Checkbox("Symmetry X", &state.symmetryX);
            ImGui::Checkbox("Twist Bones", &state.twistBones);

            SectionLabel("Selected Joint");
            const auto& h = GetSkeletonHierarchy();
            ImGui::SetNextItemWidth(-1);
            if (ImGui::BeginCombo("##joint", h[state.selectedJointIndex].name)) {
                for (int i = 0; i < J_Count; ++i) {
                    if (ImGui::Selectable(h[i].name, i == state.selectedJointIndex)) {
                        state.selectedJointIndex = i;
                    }
                }
                ImGui::EndCombo();
            }

            SectionLabel("Control Rig IK");
            ImGui::Checkbox("2-Bone Leg IK", &state.ikLegEnabled);
            ImGui::Checkbox("2-Bone Arm IK", &state.ikArmEnabled);
            ImGui::Checkbox("Foot Ground Lock", &state.footGroundLock);
            ImGui::Checkbox("Look-At Aim", &state.lookAtAim);

            ImGui::Spacing();
            if (GlassPill("Auto-Bind (M2)", true, -1.0f)) {
                state.PushToast("Voxel Geodesic solver scheduled for Milestone M2");
            }
        } else if (state.mode == WorkspaceMode::Motion) {
            ImGui::TextColored(kWhite, "Motion Match");
            const MotionCostBreakdown cost = EvaluateMotionCost(state);
            ImGui::TextColored(kWhite, "%s  F%02d", cost.activeClip, cost.activeFrame);
            ImGui::TextColored(kSilver, "KD-Tree  %.2f ms  |  %.1f m/s", cost.searchTimeMs, pose.speedMps);

            SectionLabel("Feature Weights");
            MinimalSlider("##wtp", "Trajectory Pos", &state.weightTrajPos, 0.0f, 2.0f, "%.2f");
            MinimalSlider("##wtd", "Trajectory Dir", &state.weightTrajDir, 0.0f, 2.0f, "%.2f");
            MinimalSlider("##wfp", "Foot Pose", &state.weightFootPos, 0.0f, 2.0f, "%.2f");
            MinimalSlider("##bl", "Inertialize Blend", &state.inertializeBlendSec, 0.05f, 0.45f, "%.2fs");

            SectionLabel("Live Steer (WASD)");
            MinimalSlider("##sx", "Turn", &state.steerX, -1.0f, 1.0f, "%+.2f");
            MinimalSlider("##sz", "Speed", &state.steerZ, -0.5f, 1.25f, "%.2f");

            SectionLabel("Cost Breakdown");
            ImGui::ProgressBar(Clamp(cost.poseCost / 1.2f, 0.0f, 1.0f), ImVec2(-1, 5), "");
            ImGui::ProgressBar(Clamp(cost.trajectoryCost / 1.2f, 0.0f, 1.0f), ImVec2(-1, 5), "");
            ImGui::ProgressBar(Clamp(cost.velocityCost / 1.2f, 0.0f, 1.0f), ImVec2(-1, 5), "");

            ImGui::Spacing();
            ImGui::Checkbox("Trajectory Arc", &state.showTrajectory);
            ImGui::Checkbox("Foot Contacts", &state.showFootContacts);
        } else {
            ImGui::TextColored(kWhite, "Export");
            ImGui::TextColored(kSilver, "%s", state.loadedAssetName.c_str());
            SectionLabel("Outputs");
            ImGui::Checkbox("Rigged .GLB", &state.exportRiggedGlb);
            ImGui::Checkbox("Retargeted Clips", &state.exportRetargetedClips);
            ImGui::Checkbox("Compiled .MMDB", &state.exportMmdbBinary);
            ImGui::Checkbox("C++ Runtime Header", &state.exportRuntimeHeader);
            ImGui::Spacing();
            if (GlassPill("Import .OBJ Mesh", false, -1.0f) && cb.onImportObj) cb.onImportObj();
            if (GlassPill("Save .mmproj", false, -1.0f) && cb.onSaveProject) cb.onSaveProject();
            if (GlassPill("Load .mmproj", false, -1.0f) && cb.onLoadProject) cb.onLoadProject();
            if (GlassPill("Capture Frame (F12)", true, -1.0f) && cb.onCaptureScreenshot) cb.onCaptureScreenshot();
        }
    }
    ImGui::End();
    ImGui::PopStyleVar(3);

    // 5. Bottom-Center Liquid-Glass Capsule Bar
    ImGui::SetNextWindowPos(ImVec2(W * 0.5f, H - 16), ImGuiCond_Always, ImVec2(0.5f, 1.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10, 6));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 20.0f);
    if (ImGui::Begin("##bottom_capsule", nullptr, floatFlags)) {
        DrawGlassWindowBackdrop(blurredBackdropTexId, 20.0f, 0.46f);
        if (GlassPill(state.playing ? "Pause" : "Play", state.playing)) {
            state.playing = !state.playing;
        }
        ImGui::SameLine(0, 10);
        if (state.mode == WorkspaceMode::Motion) {
            ImGui::SetNextItemWidth(210.0f);
            if (ImGui::SliderFloat("##scrub", &state.timelineScrub, 0.0f, 1.0f, "")) {
                state.animTime = state.timelineScrub * 4.0f;
            }
            ImGui::SameLine(0, 12);
            ImGui::TextColored(pose.leftFootPlanted ? kWhite : kDim, "L");
            ImGui::SameLine(0, 8);
            ImGui::TextColored(pose.rightFootPlanted ? kWhite : kDim, "R");
            ImGui::SameLine(0, 12);
            ImGui::TextColored(kSilver, "Idle · Start · Run · Pivot · Stop");
        } else {
            if (GlassPill("Still", state.posePreset == PosePreset::Still)) { state.posePreset = PosePreset::Still; state.ptAccumSamples = 0; }
            ImGui::SameLine(0, 4);
            if (GlassPill("A-Pose", state.posePreset == PosePreset::APose)) { state.posePreset = PosePreset::APose; state.ptAccumSamples = 0; }
            ImGui::SameLine(0, 4);
            if (GlassPill("T-Pose", state.posePreset == PosePreset::TPose)) { state.posePreset = PosePreset::TPose; state.ptAccumSamples = 0; }
            ImGui::SameLine(0, 4);
            if (GlassPill("Squat", state.posePreset == PosePreset::Squat)) { state.posePreset = PosePreset::Squat; state.ptAccumSamples = 0; }
            ImGui::SameLine(0, 4);
            if (GlassPill("Stride", state.posePreset == PosePreset::Stride)) { state.posePreset = PosePreset::Stride; state.ptAccumSamples = 0; }
        }
    }
    ImGui::End();
    ImGui::PopStyleVar(2);

    // 6. Subtle Bottom-Left Caption
    ImGui::SetNextWindowPos(ImVec2(20, H - 34));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(2, 2));
    if (ImGui::Begin("##caption", nullptr, floatFlags | ImGuiWindowFlags_NoInputs)) {
        const char* backendNote = (state.renderMode == RenderMode::PathTracePreview)
            ? "PT Preview (Wicked DXR in M1)"
            : "D3D11 PBR · AgX";
        ImGui::TextColored(kDim, "%s   ·   %s", state.loadedAssetName.c_str(), backendNote);
    }
    ImGui::End();
    ImGui::PopStyleVar();

    // 7. Transient Glass Toast
    if (state.statusToastTimer > 0.0f && !state.statusToast.empty()) {
        ImGui::SetNextWindowPos(ImVec2(W * 0.5f, 62), ImGuiCond_Always, ImVec2(0.5f, 0.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14, 7));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 16.0f);
        if (ImGui::Begin("##toast", nullptr, floatFlags | ImGuiWindowFlags_NoInputs)) {
            DrawGlassWindowBackdrop(blurredBackdropTexId, 16.0f, 0.58f);
            ImGui::TextColored(kWhite, "%s", state.statusToast.c_str());
        }
        ImGui::End();
        ImGui::PopStyleVar(2);
    }
}

} // namespace cs
