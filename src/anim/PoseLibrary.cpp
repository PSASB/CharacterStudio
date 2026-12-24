#include "PoseLibrary.h"

#include <algorithm>
#include <cmath>

namespace cs {

static Vec3 RotateY(const Vec3& p, float angle) {
    const float c = std::cos(angle), s = std::sin(angle);
    return {p.x * c + p.z * s, p.y, -p.x * s + p.z * c};
}

Pose EvaluateCharacterPose(const StudioState& state) {
    Pose out{};
    const bool motionActive = (state.mode == WorkspaceMode::Motion) || (state.posePreset == PosePreset::Stride);
    const PosePreset p = (state.mode == WorkspaceMode::Rig && state.posePreset == PosePreset::Still)
        ? PosePreset::APose
        : state.posePreset;

    const float t = state.animTime;
    const float speedScale = motionActive ? Clamp(std::hypot(state.steerX, state.steerZ), 0.25f, 1.25f) : 0.0f;

    float hipY = 0.96f;
    float torsoLean = 0.02f;
    float torsoTwist = 0.0f;
    float bank = 0.0f;

    Vec3 shL{0.20f, 1.44f, 0.00f}, shR{-0.20f, 1.44f, 0.00f};
    Vec3 elL{0.28f, 1.18f, -0.02f}, elR{-0.28f, 1.18f, -0.02f};
    Vec3 haL{0.31f, 0.93f, 0.08f}, haR{-0.31f, 0.93f, 0.08f};
    Vec3 hpL{0.105f, 0.92f, 0.0f}, hpR{-0.105f, 0.92f, 0.0f};
    Vec3 knL{0.115f, 0.50f, 0.04f}, knR{-0.115f, 0.50f, 0.04f};
    Vec3 ftL{0.115f, 0.07f, 0.00f}, ftR{-0.115f, 0.07f, 0.00f};

    if (motionActive) {
        const float freq = 6.2f + speedScale * 2.1f;
        const float phase = t * freq;
        const float s = std::sin(phase);
        const float c = std::cos(phase);
        const float stride = 0.34f * speedScale;
        const float lift = 0.16f * speedScale;

        hipY = 0.93f + std::abs(s) * 0.045f * speedScale;
        torsoLean = 0.16f * speedScale;
        torsoTwist = s * 0.22f * speedScale;
        bank = -state.steerX * 0.18f * speedScale;

        ftL = {0.115f + bank * 0.2f, 0.07f + std::max(0.0f, c) * lift, s * stride};
        ftR = {-0.115f + bank * 0.2f, 0.07f + std::max(0.0f, -c) * lift, -s * stride};
        knL = {0.115f + bank * 0.15f, 0.50f + std::max(0.0f, c) * lift * 0.55f, 0.09f + s * stride * 0.45f};
        knR = {-0.115f + bank * 0.15f, 0.50f + std::max(0.0f, -c) * lift * 0.55f, 0.09f - s * stride * 0.45f};

        elL = {0.25f, 1.18f, -0.06f - s * 0.16f * speedScale};
        elR = {-0.25f, 1.18f, -0.06f + s * 0.16f * speedScale};
        haL = {0.22f, 1.07f + std::max(0.0f, -s) * 0.14f, 0.14f - s * 0.28f * speedScale};
        haR = {-0.22f, 1.07f + std::max(0.0f, s) * 0.14f, 0.14f + s * 0.28f * speedScale};

        out.leftFootPlanted = (ftL.y < 0.105f);
        out.rightFootPlanted = (ftR.y < 0.105f);
        out.speedMps = 4.2f * speedScale;
    } else if (p == PosePreset::APose) {
        shL = {0.20f, 1.44f, 0.0f}; shR = {-0.20f, 1.44f, 0.0f};
        elL = {0.36f, 1.21f, -0.01f}; elR = {-0.36f, 1.21f, -0.01f};
        haL = {0.49f, 0.96f, 0.02f}; haR = {-0.49f, 0.96f, 0.02f};
        ftL = {0.13f, 0.07f, 0.0f}; ftR = {-0.13f, 0.07f, 0.0f};
        knL = {0.125f, 0.50f, 0.02f}; knR = {-0.125f, 0.50f, 0.02f};
    } else if (p == PosePreset::TPose) {
        shL = {0.20f, 1.44f, 0.0f}; shR = {-0.20f, 1.44f, 0.0f};
        elL = {0.49f, 1.44f, 0.0f}; elR = {-0.49f, 1.44f, 0.0f};
        haL = {0.77f, 1.44f, 0.0f}; haR = {-0.77f, 1.44f, 0.0f};
        ftL = {0.12f, 0.07f, 0.0f}; ftR = {-0.12f, 0.07f, 0.0f};
    } else if (p == PosePreset::Squat) {
        hipY = 0.67f;
        torsoLean = 0.24f;
        hpL = {0.13f, hipY - 0.04f, -0.04f};
        hpR = {-0.13f, hipY - 0.04f, -0.04f};
        knL = {0.20f, 0.43f, 0.24f};
        knR = {-0.20f, 0.43f, 0.24f};
        ftL = {0.20f, 0.07f, 0.00f};
        ftR = {-0.20f, 0.07f, 0.00f};
        elL = {0.27f, 1.03f, 0.22f};
        elR = {-0.27f, 1.03f, 0.22f};
        haL = {0.22f, 1.06f, 0.44f};
        haR = {-0.22f, 1.06f, 0.44f};
    } else {
        // Subtle breathing contrapposto hero stance
        const float breath = std::sin(t * 1.6f) * 0.009f;
        hipY = 0.96f + breath;
        torsoTwist = 0.14f;
        torsoLean = 0.03f;
        hpL = {0.115f, hipY - 0.03f, 0.02f};
        hpR = {-0.115f, hipY - 0.05f, -0.02f};
        knL = {0.145f, 0.50f, 0.08f};
        knR = {-0.145f, 0.50f, -0.02f};
        ftL = {0.145f, 0.07f, 0.10f};
        ftR = {-0.155f, 0.07f, -0.09f};
        elL = {0.29f, 1.21f + breath, -0.03f};
        elR = {-0.30f, 1.20f + breath, -0.09f};
        haL = {0.31f, 0.95f + breath, 0.12f};
        haR = {-0.32f, 0.94f + breath, -0.02f};
    }

    const Vec3 hips{bank * 0.10f, hipY, 0.0f};
    const Vec3 spine01{bank * 0.25f, hipY + 0.17f, torsoLean * 0.22f};
    const Vec3 spine02{bank * 0.40f, hipY + 0.34f, torsoLean * 0.45f};
    const Vec3 chest{bank * 0.52f, hipY + 0.48f, torsoLean * 0.65f};
    const Vec3 neck{bank * 0.60f, hipY + 0.60f, torsoLean * 0.78f};
    const Vec3 head{bank * 0.64f, hipY + 0.75f, torsoLean * 0.86f};

    auto twistOffset = [&](const Vec3& v) {
        return RotateY(v - chest, torsoTwist) + chest;
    };

    out.positions[J_Hips]       = hips;
    out.positions[J_Spine01]    = spine01;
    out.positions[J_Spine02]    = spine02;
    out.positions[J_Chest]      = chest;
    out.positions[J_Neck]       = neck;
    out.positions[J_Head]       = head;
    out.positions[J_Clavicle_L] = twistOffset({chest.x + 0.09f, chest.y + 0.01f, chest.z + 0.01f});
    out.positions[J_Clavicle_R] = twistOffset({chest.x - 0.09f, chest.y + 0.01f, chest.z + 0.01f});
    out.positions[J_UpperArm_L] = twistOffset({chest.x + shL.x, chest.y - 0.01f, chest.z + shL.z});
    out.positions[J_UpperArm_R] = twistOffset({chest.x + shR.x, chest.y - 0.01f, chest.z + shR.z});
    out.positions[J_LowerArm_L] = twistOffset({elL.x, elL.y + (hipY - 0.96f) * 0.85f, elL.z + torsoLean * 0.4f});
    out.positions[J_LowerArm_R] = twistOffset({elR.x, elR.y + (hipY - 0.96f) * 0.85f, elR.z + torsoLean * 0.4f});
    out.positions[J_Hand_L]     = twistOffset({haL.x, haL.y + (hipY - 0.96f) * 0.85f, haL.z + torsoLean * 0.4f});
    out.positions[J_Hand_R]     = twistOffset({haR.x, haR.y + (hipY - 0.96f) * 0.85f, haR.z + torsoLean * 0.4f});
    out.positions[J_Thigh_L]    = hpL;
    out.positions[J_Thigh_R]    = hpR;
    out.positions[J_Calf_L]     = knL;
    out.positions[J_Calf_R]     = knR;
    out.positions[J_Foot_L]     = ftL;
    out.positions[J_Foot_R]     = ftR;
    out.positions[J_Toe_L]      = {ftL.x, std::max(0.02f, ftL.y - 0.045f), ftL.z + 0.145f};
    out.positions[J_Toe_R]      = {ftR.x, std::max(0.02f, ftR.y - 0.045f), ftR.z + 0.145f};
    return out;
}

} // namespace cs
