#include "MeshBuilder.h"
#include "../motion_matching/Trajectory.h"

#include <cmath>
#include <vector>

namespace cs {

static constexpr float kPi = 3.14159265359f;

static void BuildBasis(const Vec3& dir, Vec3& right, Vec3& fwd) {
    const Vec3 up = (std::abs(dir.y) > 0.92f) ? Vec3{0.0f, 0.0f, 1.0f} : Vec3{0.0f, 1.0f, 0.0f};
    right = Normalize(Cross(up, dir));
    fwd = Cross(dir, right);
}

static void AppendCapsule(
    MeshData& mesh,
    const Vec3& a,
    const Vec3& b,
    float rA,
    float rB,
    const Vec3& color,
    float roughness,
    float metallic,
    float matId,
    float wA,
    float wB,
    int slices = 22,
    int stacks = 6)
{
    Vec3 axis = b - a;
    const float len = Length(axis);
    const Vec3 dir = (len > 1e-5f) ? (axis / len) : Vec3{0.0f, 1.0f, 0.0f};
    Vec3 u, v;
    BuildBasis(dir, u, v);

    const uint32_t base = static_cast<uint32_t>(mesh.vertices.size());
    const int totalRings = stacks + 4; // 2 hemisphere caps + tapered shaft

    for (int ri = 0; ri <= totalRings; ++ri) {
        Vec3 center;
        float radius;
        float nyOffset = 0.0f;
        float weight = wA;

        if (ri <= 2) {
            const float phi = -kPi * 0.5f + (static_cast<float>(ri) / 2.0f) * (kPi * 0.5f);
            center = a + dir * (std::sin(phi) * rA * 0.85f);
            radius = std::max(0.002f, std::cos(phi) * rA);
            nyOffset = std::sin(phi);
            weight = wA;
        } else if (ri >= totalRings - 2) {
            const float k = static_cast<float>(ri - (totalRings - 2)) / 2.0f;
            const float phi = k * (kPi * 0.5f);
            center = b + dir * (std::sin(phi) * rB * 0.85f);
            radius = std::max(0.002f, std::cos(phi) * rB);
            nyOffset = std::sin(phi);
            weight = wB;
        } else {
            const float s = static_cast<float>(ri - 2) / static_cast<float>(totalRings - 4);
            // Subtle sculptural swell in middle of limb segment
            const float swell = 1.0f + std::sin(s * kPi) * 0.06f;
            center = Lerp(a, b, s);
            radius = (rA + (rB - rA) * s) * swell;
            nyOffset = (rA - rB) / std::max(0.05f, len);
            weight = wA + (wB - wA) * s;
        }

        for (int si = 0; si <= slices; ++si) {
            const float theta = (static_cast<float>(si) / static_cast<float>(slices)) * kPi * 2.0f;
            const float ct = std::cos(theta), st = std::sin(theta);
            const Vec3 radial = u * ct + v * st;
            const Vec3 normal = Normalize(radial * std::sqrt(std::max(0.0f, 1.0f - nyOffset * nyOffset)) + dir * nyOffset);

            Vertex vert;
            vert.pos = center + radial * radius;
            vert.normal = normal;
            vert.color = color;
            vert.roughness = roughness;
            vert.metallic = metallic;
            vert.materialId = matId;
            vert.weight = weight;
            mesh.vertices.push_back(vert);
        }
    }

    const int stride = slices + 1;
    for (int ri = 0; ri < totalRings; ++ri) {
        for (int si = 0; si < slices; ++si) {
            const uint32_t i0 = base + ri * stride + si;
            const uint32_t i1 = i0 + 1;
            const uint32_t i2 = i0 + stride;
            const uint32_t i3 = i2 + 1;
            mesh.indices.push_back(i0);
            mesh.indices.push_back(i2);
            mesh.indices.push_back(i1);
            mesh.indices.push_back(i1);
            mesh.indices.push_back(i2);
            mesh.indices.push_back(i3);
        }
    }
}

static void AppendEllipsoid(
    MeshData& mesh,
    const Vec3& center,
    const Vec3& radii,
    const Vec3& color,
    float roughness,
    float metallic,
    float matId,
    float weight,
    int slices = 28,
    int stacks = 16)
{
    const uint32_t base = static_cast<uint32_t>(mesh.vertices.size());
    for (int st = 0; st <= stacks; ++st) {
        const float phi = -kPi * 0.5f + (static_cast<float>(st) / static_cast<float>(stacks)) * kPi;
        const float cp = std::cos(phi), sp = std::sin(phi);
        for (int sl = 0; sl <= slices; ++sl) {
            const float th = (static_cast<float>(sl) / static_cast<float>(slices)) * kPi * 2.0f;
            const float ct = std::cos(th), snt = std::sin(th);
            const Vec3 dir{cp * ct, sp, cp * snt};
            Vertex vert;
            vert.pos = {center.x + dir.x * radii.x, center.y + dir.y * radii.y, center.z + dir.z * radii.z};
            vert.normal = Normalize({dir.x / radii.x, dir.y / radii.y, dir.z / radii.z});
            vert.color = color;
            vert.roughness = roughness;
            vert.metallic = metallic;
            vert.materialId = matId;
            vert.weight = weight;
            mesh.vertices.push_back(vert);
        }
    }
    const int stride = slices + 1;
    for (int st = 0; st < stacks; ++st) {
        for (int sl = 0; sl < slices; ++sl) {
            const uint32_t i0 = base + st * stride + sl;
            const uint32_t i1 = i0 + 1;
            const uint32_t i2 = i0 + stride;
            const uint32_t i3 = i2 + 1;
            mesh.indices.push_back(i0);
            mesh.indices.push_back(i2);
            mesh.indices.push_back(i1);
            mesh.indices.push_back(i1);
            mesh.indices.push_back(i2);
            mesh.indices.push_back(i3);
        }
    }
}

void BuildStudioCharacterMesh(const Pose& pose, int selectedJoint, MeshData& outMesh) {
    outMesh.Clear();
    const auto& J = pose.positions;

    auto jw = [&](int id) -> float {
        if (id == selectedJoint) return 1.0f;
        const auto& h = GetSkeletonHierarchy();
        if (h[id].parent == selectedJoint || h[selectedJoint].parent == id) return 0.42f;
        return 0.0f;
    };

    // Gallery artistic material palette: warm bone ceramic armor + matte charcoal woven suit + brushed titanium + SSS skin
    const Vec3 cArmor{0.58f, 0.56f, 0.52f};
    const Vec3 cSlate{0.19f, 0.19f, 0.20f};
    const Vec3 cSuit{0.13f, 0.13f, 0.14f};
    const Vec3 cTitanium{0.70f, 0.67f, 0.63f};
    const Vec3 cSkin{0.78f, 0.58f, 0.47f};

    // Pelvis & torso core (clean non-overlapping sculptural proportions)
    AppendEllipsoid(outMesh, J[J_Hips], {0.148f, 0.088f, 0.106f}, cSuit, 0.72f, 0.02f, 1.0f, jw(J_Hips));
    AppendCapsule(outMesh, J[J_Hips], J[J_Spine02], 0.118f, 0.132f, cSuit, 0.72f, 0.03f, 1.0f, jw(J_Hips), jw(J_Spine02));
    AppendCapsule(outMesh, J[J_Spine02], J[J_Chest] + Vec3{0.0f, 0.02f, 0.0f}, 0.136f, 0.162f, cArmor, 0.38f, 0.22f, 0.0f, jw(J_Spine02), jw(J_Chest));

    // Neck & realistic sculpted head (warm SSS skin + subtle visor / brow band)
    AppendCapsule(outMesh, J[J_Chest] + Vec3{0.0f, 0.03f, 0.0f}, J[J_Neck] + Vec3{0.0f, 0.03f, 0.0f}, 0.068f, 0.056f, cSkin, 0.52f, 0.0f, 3.0f, jw(J_Chest), jw(J_Neck));
    AppendEllipsoid(outMesh, J[J_Head], {0.088f, 0.118f, 0.102f}, cSkin, 0.46f, 0.0f, 3.0f, jw(J_Head));
    AppendEllipsoid(outMesh, J[J_Head] + Vec3{0.0f, 0.028f, 0.014f}, {0.092f, 0.062f, 0.098f}, cSlate, 0.34f, 0.35f, 0.0f, jw(J_Head));
    AppendEllipsoid(outMesh, J[J_Head] + Vec3{0.0f, 0.014f, 0.068f}, {0.070f, 0.019f, 0.045f}, cTitanium, 0.18f, 0.88f, 2.0f, jw(J_Head));

    // Shoulder pauldrons & clavicles
    AppendCapsule(outMesh, J[J_Chest], J[J_UpperArm_L], 0.105f, 0.078f, cArmor, 0.38f, 0.25f, 0.0f, jw(J_Chest), jw(J_UpperArm_L));
    AppendCapsule(outMesh, J[J_Chest], J[J_UpperArm_R], 0.105f, 0.078f, cArmor, 0.38f, 0.25f, 0.0f, jw(J_Chest), jw(J_UpperArm_R));
    AppendEllipsoid(outMesh, J[J_UpperArm_L] + Vec3{0.01f, 0.02f, 0.0f}, {0.088f, 0.080f, 0.086f}, cArmor, 0.34f, 0.28f, 0.0f, jw(J_UpperArm_L));
    AppendEllipsoid(outMesh, J[J_UpperArm_R] + Vec3{-0.01f, 0.02f, 0.0f}, {0.088f, 0.080f, 0.086f}, cArmor, 0.34f, 0.28f, 0.0f, jw(J_UpperArm_R));

    // Arms & articulated titanium joints
    AppendCapsule(outMesh, J[J_UpperArm_L], J[J_LowerArm_L], 0.064f, 0.050f, cSuit, 0.68f, 0.05f, 1.0f, jw(J_UpperArm_L), jw(J_LowerArm_L));
    AppendCapsule(outMesh, J[J_UpperArm_R], J[J_LowerArm_R], 0.064f, 0.050f, cSuit, 0.68f, 0.05f, 1.0f, jw(J_UpperArm_R), jw(J_LowerArm_R));
    AppendEllipsoid(outMesh, J[J_LowerArm_L], {0.054f, 0.054f, 0.054f}, cTitanium, 0.24f, 0.85f, 2.0f, jw(J_LowerArm_L));
    AppendEllipsoid(outMesh, J[J_LowerArm_R], {0.054f, 0.054f, 0.054f}, cTitanium, 0.24f, 0.85f, 2.0f, jw(J_LowerArm_R));
    AppendCapsule(outMesh, J[J_LowerArm_L], J[J_Hand_L], 0.048f, 0.036f, cArmor, 0.38f, 0.24f, 0.0f, jw(J_LowerArm_L), jw(J_Hand_L));
    AppendCapsule(outMesh, J[J_LowerArm_R], J[J_Hand_R], 0.048f, 0.036f, cArmor, 0.38f, 0.24f, 0.0f, jw(J_LowerArm_R), jw(J_Hand_R));
    AppendEllipsoid(outMesh, J[J_Hand_L], {0.036f, 0.052f, 0.042f}, cSlate, 0.48f, 0.15f, 0.0f, jw(J_Hand_L));
    AppendEllipsoid(outMesh, J[J_Hand_R], {0.036f, 0.052f, 0.042f}, cSlate, 0.48f, 0.15f, 0.0f, jw(J_Hand_R));

    // Legs & sculpted boots
    AppendCapsule(outMesh, J[J_Thigh_L], J[J_Calf_L], 0.088f, 0.064f, cSuit, 0.72f, 0.04f, 1.0f, jw(J_Thigh_L), jw(J_Calf_L));
    AppendCapsule(outMesh, J[J_Thigh_R], J[J_Calf_R], 0.088f, 0.064f, cSuit, 0.72f, 0.04f, 1.0f, jw(J_Thigh_R), jw(J_Calf_R));
    AppendEllipsoid(outMesh, J[J_Calf_L], {0.066f, 0.066f, 0.070f}, cTitanium, 0.26f, 0.82f, 2.0f, jw(J_Calf_L));
    AppendEllipsoid(outMesh, J[J_Calf_R], {0.066f, 0.066f, 0.070f}, cTitanium, 0.26f, 0.82f, 2.0f, jw(J_Calf_R));
    AppendCapsule(outMesh, J[J_Calf_L], J[J_Foot_L], 0.062f, 0.044f, cSlate, 0.42f, 0.20f, 0.0f, jw(J_Calf_L), jw(J_Foot_L));
    AppendCapsule(outMesh, J[J_Calf_R], J[J_Foot_R], 0.062f, 0.044f, cSlate, 0.42f, 0.20f, 0.0f, jw(J_Calf_R), jw(J_Foot_R));
    AppendCapsule(outMesh, J[J_Foot_L] + Vec3{0.0f, -0.02f, -0.03f}, J[J_Toe_L], 0.048f, 0.038f, cArmor, 0.36f, 0.26f, 0.0f, jw(J_Foot_L), jw(J_Toe_L));
    AppendCapsule(outMesh, J[J_Foot_R] + Vec3{0.0f, -0.02f, -0.03f}, J[J_Toe_R], 0.048f, 0.038f, cArmor, 0.36f, 0.26f, 0.0f, jw(J_Foot_R), jw(J_Toe_R));
}

void BuildGroundShadowDisc(const Pose& /*pose*/, MeshData& outMesh) {
    outMesh.Clear();
    // True alpha-faded soft contact shadow disc sitting seamlessly on the cyclorama
    const int segs = 48;
    const float radius = 0.85f;
    Vertex center;
    center.pos = {0.0f, 0.002f, 0.0f};
    center.normal = {0.0f, 1.0f, 0.0f};
    center.color = {0.0f, 0.0f, 0.0f};
    center.materialId = -1.0f;
    center.weight = 0.0f; // 0 = darkest center
    outMesh.vertices.push_back(center);

    for (int i = 0; i <= segs; ++i) {
        const float th = (static_cast<float>(i) / static_cast<float>(segs)) * kPi * 2.0f;
        Vertex v;
        v.pos = {std::cos(th) * radius, 0.002f, std::sin(th) * radius};
        v.normal = {0.0f, 1.0f, 0.0f};
        v.color = {0.0f, 0.0f, 0.0f};
        v.materialId = -1.0f;
        v.weight = 1.0f; // 1 = fully transparent outer edge
        outMesh.vertices.push_back(v);
    }
    for (int i = 1; i <= segs; ++i) {
        outMesh.indices.push_back(0);
        outMesh.indices.push_back(i + 1);
        outMesh.indices.push_back(i);
    }
}

static void PushCircle(std::vector<LineVertex>& lines, const Vec3& center, float r, const Vec4& col, int axis, int segs = 36) {
    for (int i = 0; i < segs; ++i) {
        const float a0 = (static_cast<float>(i) / segs) * kPi * 2.0f;
        const float a1 = (static_cast<float>(i + 1) / segs) * kPi * 2.0f;
        auto pt = [&](float a) -> Vec3 {
            if (axis == 0) return {center.x, center.y + std::cos(a) * r, center.z + std::sin(a) * r};
            if (axis == 1) return {center.x + std::cos(a) * r, center.y, center.z + std::sin(a) * r};
            return {center.x + std::cos(a) * r, center.y + std::sin(a) * r, center.z};
        };
        lines.push_back({pt(a0), col});
        lines.push_back({pt(a1), col});
    }
}

void BuildViewportOverlayLines(const StudioState& state, const Pose& pose, std::vector<LineVertex>& outLines) {
    outLines.clear();

    // Subtle fading radial floor grid
    if (state.showGrid) {
        const int half = 6;
        const float step = 0.5f;
        for (int i = -half; i <= half; ++i) {
            const float coord = i * step;
            const float alpha = std::max(0.03f, 0.20f - std::abs(static_cast<float>(i)) * 0.028f);
            const Vec4 c{0.88f, 0.85f, 0.79f, alpha};
            outLines.push_back({{coord, 0.004f, -half * step}, {c.x, c.y, c.z, 0.0f}});
            outLines.push_back({{coord, 0.004f, 0.0f}, c});
            outLines.push_back({{coord, 0.004f, 0.0f}, c});
            outLines.push_back({{coord, 0.004f, half * step}, {c.x, c.y, c.z, 0.0f}});

            outLines.push_back({{-half * step, 0.004f, coord}, {c.x, c.y, c.z, 0.0f}});
            outLines.push_back({{0.0f, 0.004f, coord}, c});
            outLines.push_back({{0.0f, 0.004f, coord}, c});
            outLines.push_back({{half * step, 0.004f, coord}, {c.x, c.y, c.z, 0.0f}});
        }
        PushCircle(outLines, {0.0f, 0.005f, 0.0f}, 0.72f, {0.88f, 0.85f, 0.79f, 0.16f}, 1, 64);
    }

    // Hairline ivory skeleton overlay (Rig mode or toggled)
    if (state.showSkeleton || state.mode == WorkspaceMode::Rig) {
        const auto& h = GetSkeletonHierarchy();
        const Vec4 boneCol{0.94f, 0.92f, 0.88f, state.mode == WorkspaceMode::Rig ? 0.92f : 0.72f};
        for (int i = 1; i < J_Count; ++i) {
            outLines.push_back({pose.positions[h[i].parent], boneCol});
            outLines.push_back({pose.positions[i], boneCol});
        }
        if (state.mode == WorkspaceMode::Rig && state.selectedJointIndex >= 0 && state.selectedJointIndex < J_Count) {
            const Vec3 jp = pose.positions[state.selectedJointIndex];
            // Minimal tasteful warm-sand ring gizmo (3 subtle orthogonal circles)
            PushCircle(outLines, jp, 0.145f, {0.89f, 0.72f, 0.49f, 0.95f}, 0, 40);
            PushCircle(outLines, jp, 0.145f, {0.93f, 0.91f, 0.86f, 0.50f}, 1, 40);
            PushCircle(outLines, jp, 0.145f, {0.72f, 0.80f, 0.86f, 0.50f}, 2, 40);
        }
    }

    // Motion Matching trajectory ribbon + amber ghost arc + foot-contact rings
    if (state.mode == WorkspaceMode::Motion) {
        if (state.showTrajectory) {
            const auto arc = EvaluateTrajectoryArc(state);
            const Vec4 desiredCol{0.95f, 0.93f, 0.88f, 0.95f};
            const Vec4 matchedCol{0.89f, 0.72f, 0.49f, 0.82f};
            for (size_t i = 0; i + 1 < arc.size(); ++i) {
                outLines.push_back({arc[i].desiredPos, desiredCol});
                outLines.push_back({arc[i + 1].desiredPos, desiredCol});
                if (i % 2 == 0) {
                    outLines.push_back({arc[i].matchedPos, matchedCol});
                    outLines.push_back({arc[i + 1].matchedPos, matchedCol});
                }
            }
            // Small sample markers along future trajectory (+0.2s / +0.4s / +0.6s / +1.0s)
            for (size_t idx : {4u, 9u, 14u, 19u}) {
                PushCircle(outLines, arc[idx].desiredPos, 0.045f, desiredCol, 1, 16);
            }
        }
        if (state.showFootContacts) {
            const Vec4 sage{0.50f, 0.72f, 0.59f, 0.95f};
            const Vec4 sand{0.89f, 0.72f, 0.49f, 0.75f};
            PushCircle(outLines, {pose.positions[J_Foot_L].x, 0.014f, pose.positions[J_Foot_L].z + 0.05f},
                0.11f, pose.leftFootPlanted ? sage : sand, 1, 28);
            PushCircle(outLines, {pose.positions[J_Foot_R].x, 0.014f, pose.positions[J_Foot_R].z + 0.05f},
                0.11f, pose.rightFootPlanted ? sage : sand, 1, 28);
        }
    }
}

} // namespace cs
