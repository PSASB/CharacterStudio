#include "StudioUI.h"
#include "../motion_matching/Trajectory.h"
#include "../rig/Skeleton.h"

#include <imgui.h>
#include <algorithm>
#include <cstdio>

namespace cs {

static const ImVec4 kSand(0.886f, 0.722f, 0.486f, 1.0f);
static const ImVec4 kSage(0.498f, 0.722f, 0.588f, 1.0f);
static const ImVec4 kMuted(0.56f, 0.54f, 0.51f, 1.0f);
static const ImVec4 kIvory(0.925f, 0.916f, 0.894f, 1.0f);

static bool MinimalTab(const char* label, bool active) {
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(1, 1, 1, 0.06f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(1, 1, 1, 0.09f));
    ImGui::PushStyleColor(ImGuiCol_Text, active ? kIvory : kMuted);
    const bool clicked = ImGui::Button(label);
    ImGui::PopStyleColor(4);

    if (active) {
        ImVec2 mn = ImGui::GetItemRectMin();
        ImVec2 mx = ImGui::GetItemRectMax();
        const float cx = (mn.x + mx.x) * 0.5f;
        ImGui::GetWindowDrawList()->AddCircleFilled(ImVec2(cx, mx.y + 1.0f), 2.1f, ImGui::GetColorU32(kSand));
    }
    return clicked;
}

static bool QuietPill(const char* label, bool active, float width = 0.0f) {
    if (active) {
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.886f, 0.722f, 0.486f, 0.22f));
        ImGui::PushStyleColor(ImGuiCol_Text, kSand);
    } else {
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.18f, 0.17f, 0.16f, 0.45f));
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.76f, 0.74f, 0.70f, 1.0f));
    }
    const bool clicked = ImGui::Button(label, ImVec2(width, 0.0f));
    ImGui::PopStyleColor(2);
    return clicked;
}

static bool MinimalSlider(const char* id, const char* label, float* value, float minV, float maxV, const char* fmt) {
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.76f, 0.74f, 0.70f, 1.0f));
    ImGui::TextUnformatted(label);
    ImGui::PopStyleColor();
    char buf[48];
    std::snprintf(buf, sizeof(buf), fmt, *value);
    const float tw = ImGui::CalcTextSize(buf).x;
    ImGui::SameLine(ImGui::GetContentRegionMax().x - tw);
    ImGui::TextColored(kIvory, "%s", buf);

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
        IM_COL32(38, 35, 32, 255), IM_COL32(46, 48, 56, 255),
        IM_COL32(18, 17, 16, 255), IM_COL32(24, 21, 19, 255));
    // Soft horizon hairline
    const float hy = p0.y + h * 0.56f;
    dl->AddLine(ImVec2(p0.x, hy), ImVec2(p1.x, hy), IM_COL32(236, 234, 228, 32));
    dl->AddRect(p0, p1, IM_COL32(236, 234, 228, 28), 6.0f);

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
        const ImU32 col = ImGui::GetColorU32(ImVec4(L.color.x, L.color.y, L.color.z, 1.0f));
        const ImU32 halo = ImGui::GetColorU32(ImVec4(L.color.x, L.color.y, L.color.z, 0.25f));
        dl->AddCircleFilled(lp, 10.0f, halo);
        dl->AddCircleFilled(lp, 4.8f, col);
        dl->AddCircle(lp, 5.8f, IM_COL32(255, 255, 255, 190), 16, 1.1f);
    }
}

static void SectionLabel(const char* txt) {
    ImGui::Spacing();
    ImGui::PushStyleColor(ImGuiCol_Text, kMuted);
    ImGui::TextUnformatted(txt);
    ImGui::PopStyleColor();
}

void DrawArtisticStudioUI(StudioState& state, const Pose& pose, float fps, const UiCallbacks& cb) {
    const ImGuiIO& io = ImGui::GetIO();
    const float W = io.DisplaySize.x;
    const float H = io.DisplaySize.y;
    const ImGuiWindowFlags floatFlags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                                        ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize;

    if (!state.uiVisible) {
        // Ultra-subtle corner hint in clean showcase mode
        ImGui::SetNextWindowPos(ImVec2(18, H - 38));
        ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.08f, 0.08f, 0.07f, 0.35f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
        if (ImGui::Begin("##hidden_hint", nullptr, floatFlags | ImGuiWindowFlags_NoInputs)) {
            ImGui::TextDisabled("H: Show UI   F12: Capture");
        }
        ImGui::End();
        ImGui::PopStyleVar();
        ImGui::PopStyleColor();
        return;
    }

    // 1. Top-Left Minimal Wordmark
    ImGui::SetNextWindowPos(ImVec2(20, 16));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(4, 4));
    if (ImGui::Begin("##wordmark", nullptr, floatFlags | ImGuiWindowFlags_NoInputs)) {
        ImGui::TextUnformatted("CharacterStudio");
        ImGui::SameLine(0, 8);
        ImGui::TextDisabled("M0");
    }
    ImGui::End();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor();

    // 2. Top-Center Floating Glass Workspace Pill (Look · Rig · Motion · Export)
    ImGui::SetNextWindowPos(ImVec2(W * 0.5f, 14), ImGuiCond_Always, ImVec2(0.5f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10, 5));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 18.0f);
    if (ImGui::Begin("##top_tabs", nullptr, floatFlags)) {
        if (MinimalTab("Look", state.mode == WorkspaceMode::Look)) {
            state.mode = WorkspaceMode::Look;
            if (state.shadingMode == ShadingMode::WeightWash) state.shadingMode = ShadingMode::Lit;
        }
        ImGui::SameLine(0, 14);
        if (MinimalTab("Rig", state.mode == WorkspaceMode::Rig)) {
            state.mode = WorkspaceMode::Rig;
            state.shadingMode = ShadingMode::WeightWash;
        }
        ImGui::SameLine(0, 14);
        if (MinimalTab("Motion", state.mode == WorkspaceMode::Motion)) {
            state.mode = WorkspaceMode::Motion;
            if (state.shadingMode == ShadingMode::WeightWash) state.shadingMode = ShadingMode::Lit;
        }
        ImGui::SameLine(0, 14);
        if (MinimalTab("Export", state.mode == WorkspaceMode::Export)) {
            state.mode = WorkspaceMode::Export;
            if (state.shadingMode == ShadingMode::WeightWash) state.shadingMode = ShadingMode::Lit;
        }
    }
    ImGui::End();
    ImGui::PopStyleVar(2);

    // 3. Top-Right Floating RT | PT Toggle & Capture
    ImGui::SetNextWindowPos(ImVec2(W - 20, 14), ImGuiCond_Always, ImVec2(1.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8, 5));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 18.0f);
    if (ImGui::Begin("##top_right", nullptr, floatFlags)) {
        if (QuietPill("RT", state.renderMode == RenderMode::HybridRT)) {
            state.renderMode = RenderMode::HybridRT;
        }
        ImGui::SameLine(0, 4);
        if (QuietPill("PT", state.renderMode == RenderMode::PathTracePreview)) {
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
        ImGui::TextDisabled("%s", stat);
        ImGui::SameLine(0, 10);
        if (QuietPill("Capture", false)) {
            if (cb.onCaptureScreenshot) cb.onCaptureScreenshot();
        }
    }
    ImGui::End();
    ImGui::PopStyleVar(2);

    // 4. Right Edge Slim Floating Glass Strip (Context-aware, ultra-calm)
    const float stripW = 228.0f;
    ImGui::SetNextWindowPos(ImVec2(W - 18, 60), ImGuiCond_Always, ImVec2(1.0f, 0.0f));
    ImGui::SetNextWindowSizeConstraints(ImVec2(stripW, 80.0f), ImVec2(stripW, H - 84.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(13, 10));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(7, 3.5f));
    if (ImGui::Begin("##inspector_strip", nullptr, floatFlags)) {
        if (state.mode == WorkspaceMode::Look) {
            ImGui::TextUnformatted("Sky & Lens");
            ImGui::SameLine(stripW - 72.0f);
            if (QuietPill("Import", false)) {
                if (cb.onImportObj) cb.onImportObj();
            }

            DrawHdriSkyDome(state);
            if (MinimalSlider("##skyrot", "Sky Rotation", &state.skyRotationDeg, 0.0f, 360.0f, "%.0f°")) state.ptAccumSamples = 0;
            if (MinimalSlider("##exp", "Exposure", &state.exposureEv, -1.5f, 1.5f, "%+.2f EV")) state.ptAccumSamples = 0;
            MinimalSlider("##lens", "Focal Length", &state.focalLengthMm, 24.0f, 135.0f, "%.0f mm");
            MinimalSlider("##ap", "Aperture", &state.apertureFStop, 1.4f, 11.0f, "f/%.1f");

            if (QuietPill("Studio", state.lightingPreset == LightingPreset::StudioSoftbox, 61)) state.ApplyLightingPreset(LightingPreset::StudioSoftbox);
            ImGui::SameLine(0, 4);
            if (QuietPill("Dramatic", state.lightingPreset == LightingPreset::Chiaroscuro, 67)) state.ApplyLightingPreset(LightingPreset::Chiaroscuro);
            ImGui::SameLine(0, 4);
            if (QuietPill("Soft", state.lightingPreset == LightingPreset::Overcast, 56)) state.ApplyLightingPreset(LightingPreset::Overcast);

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
            ImGui::TextUnformatted("Rig & Skin");
            SectionLabel("Bone-Map Preset");
            const char* presets[] = {"MetaHuman", "UE5 Mannequin", "Mixamo", "CC4", "Rigify", "VRM 1.0"};
            int bp = static_cast<int>(state.boneMapPreset);
            ImGui::SetNextItemWidth(-1);
            if (ImGui::Combo("##bp", &bp, presets, 6)) {
                state.boneMapPreset = static_cast<BoneMapPreset>(bp);
                state.PushToast(std::string("Preset: ") + GetBoneMapPresetLabel(bp));
            }

            SectionLabel("Binding Solver");
            if (QuietPill("Voxel", state.bindSolver == BindSolver::VoxelGeodesic, 62)) state.bindSolver = BindSolver::VoxelGeodesic;
            ImGui::SameLine(0, 4);
            if (QuietPill("BBW", state.bindSolver == BindSolver::BBW, 60)) state.bindSolver = BindSolver::BBW;
            ImGui::SameLine(0, 4);
            if (QuietPill("Heat", state.bindSolver == BindSolver::Heat, 60)) state.bindSolver = BindSolver::Heat;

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
            if (QuietPill("Auto-Bind (M2)", true, -1.0f)) {
                state.PushToast("Voxel Geodesic solver scheduled for Milestone M2");
            }
        } else if (state.mode == WorkspaceMode::Motion) {
            ImGui::TextUnformatted("Motion Match");
            const MotionCostBreakdown cost = EvaluateMotionCost(state);
            ImGui::TextColored(kSand, "%s  F%02d", cost.activeClip, cost.activeFrame);
            ImGui::TextDisabled("KD-Tree  %.2f ms  |  %.1f m/s", cost.searchTimeMs, pose.speedMps);

            SectionLabel("Feature Weights");
            MinimalSlider("##wtp", "Trajectory Pos", &state.weightTrajPos, 0.0f, 2.0f, "%.2f");
            MinimalSlider("##wtd", "Trajectory Dir", &state.weightTrajDir, 0.0f, 2.0f, "%.2f");
            MinimalSlider("##wfp", "Foot Pose", &state.weightFootPos, 0.0f, 2.0f, "%.2f");
            MinimalSlider("##bl", "Inertialize Blend", &state.inertializeBlendSec, 0.05f, 0.45f, "%.2fs");

            SectionLabel("Live Steer (WASD)");
            MinimalSlider("##sx", "Turn", &state.steerX, -1.0f, 1.0f, "%+.2f");
            MinimalSlider("##sz", "Speed", &state.steerZ, -0.5f, 1.25f, "%.2f");

            SectionLabel("Cost Breakdown");
            ImGui::ProgressBar(Clamp(cost.poseCost / 1.2f, 0.0f, 1.0f), ImVec2(-1, 6), "");
            ImGui::ProgressBar(Clamp(cost.trajectoryCost / 1.2f, 0.0f, 1.0f), ImVec2(-1, 6), "");
            ImGui::ProgressBar(Clamp(cost.velocityCost / 1.2f, 0.0f, 1.0f), ImVec2(-1, 6), "");

            ImGui::Spacing();
            ImGui::Checkbox("Trajectory Arc", &state.showTrajectory);
            ImGui::Checkbox("Foot Contacts", &state.showFootContacts);
        } else {
            ImGui::TextUnformatted("Export");
            ImGui::TextDisabled("%s", state.loadedAssetName.c_str());
            SectionLabel("Outputs");
            ImGui::Checkbox("Rigged .GLB", &state.exportRiggedGlb);
            ImGui::Checkbox("Retargeted Clips", &state.exportRetargetedClips);
            ImGui::Checkbox("Compiled .MMDB", &state.exportMmdbBinary);
            ImGui::Checkbox("C++ Runtime Header", &state.exportRuntimeHeader);
            ImGui::Spacing();
            if (QuietPill("Import .OBJ Mesh", false, -1.0f) && cb.onImportObj) cb.onImportObj();
            if (QuietPill("Save .mmproj", false, -1.0f) && cb.onSaveProject) cb.onSaveProject();
            if (QuietPill("Load .mmproj", false, -1.0f) && cb.onLoadProject) cb.onLoadProject();
            if (QuietPill("Capture Frame (F12)", true, -1.0f) && cb.onCaptureScreenshot) cb.onCaptureScreenshot();
        }
    }
    ImGui::End();
    ImGui::PopStyleVar(2);

    // 5. Bottom-Center Floating Glass Capsule Bar (expands into sleek timeline in Motion mode)
    ImGui::SetNextWindowPos(ImVec2(W * 0.5f, H - 18), ImGuiCond_Always, ImVec2(0.5f, 1.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(14, 8));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 16.0f);
    if (ImGui::Begin("##bottom_capsule", nullptr, floatFlags)) {
        if (QuietPill(state.playing ? "Pause" : "Play", state.playing)) {
            state.playing = !state.playing;
        }
        ImGui::SameLine(0, 12);
        if (state.mode == WorkspaceMode::Motion) {
            ImGui::SetNextItemWidth(220.0f);
            if (ImGui::SliderFloat("##scrub", &state.timelineScrub, 0.0f, 1.0f, "")) {
                state.animTime = state.timelineScrub * 4.0f;
            }
            ImGui::SameLine(0, 12);
            ImGui::TextColored(pose.leftFootPlanted ? kSage : kSand, "L");
            ImGui::SameLine(0, 8);
            ImGui::TextColored(pose.rightFootPlanted ? kSage : kSand, "R");
            ImGui::SameLine(0, 12);
            ImGui::TextDisabled("Idle · Start · Run · Pivot · Stop");
        } else {
            if (QuietPill("Still", state.posePreset == PosePreset::Still)) { state.posePreset = PosePreset::Still; state.ptAccumSamples = 0; }
            ImGui::SameLine(0, 6);
            if (QuietPill("A-Pose", state.posePreset == PosePreset::APose)) { state.posePreset = PosePreset::APose; state.ptAccumSamples = 0; }
            ImGui::SameLine(0, 6);
            if (QuietPill("T-Pose", state.posePreset == PosePreset::TPose)) { state.posePreset = PosePreset::TPose; state.ptAccumSamples = 0; }
            ImGui::SameLine(0, 6);
            if (QuietPill("Squat", state.posePreset == PosePreset::Squat)) { state.posePreset = PosePreset::Squat; state.ptAccumSamples = 0; }
            ImGui::SameLine(0, 6);
            if (QuietPill("Stride", state.posePreset == PosePreset::Stride)) { state.posePreset = PosePreset::Stride; state.ptAccumSamples = 0; }
        }
    }
    ImGui::End();
    ImGui::PopStyleVar(2);

    // 6. Subtle Bottom-Left Asset / Mode Label (tiny quiet caption)
    ImGui::SetNextWindowPos(ImVec2(20, H - 36));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(2, 2));
    if (ImGui::Begin("##caption", nullptr, floatFlags | ImGuiWindowFlags_NoInputs)) {
        const char* backendNote = (state.renderMode == RenderMode::PathTracePreview)
            ? "PT Preview (Wicked DXR in M1)"
            : "D3D11 PBR · AgX";
        ImGui::TextDisabled("%s   •   %s", state.loadedAssetName.c_str(), backendNote);
    }
    ImGui::End();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor();

    // 7. Transient Toast
    if (state.statusToastTimer > 0.0f && !state.statusToast.empty()) {
        ImGui::SetNextWindowPos(ImVec2(W * 0.5f, 64), ImGuiCond_Always, ImVec2(0.5f, 0.0f));
        ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.11f, 0.105f, 0.095f, 0.88f));
        if (ImGui::Begin("##toast", nullptr, floatFlags | ImGuiWindowFlags_NoInputs)) {
            ImGui::TextColored(kSand, "%s", state.statusToast.c_str());
        }
        ImGui::End();
        ImGui::PopStyleColor();
    }
}

} // namespace cs
