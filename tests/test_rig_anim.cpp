#include "../src/anim/IkSolver.h"
#include "../src/anim/Retargeter.h"
#include "../src/rig/AutoRigger.h"

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <iostream>
#include <utility>

namespace {

bool IsFinite(const cs::Vec3& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

cs::MeshData BuildSimpleHumanoidProxy(const std::array<cs::Vec3, cs::J_Count>& joints) {
    cs::MeshData mesh;
    // Place vertices near every joint and along simple triangles so adjacency smoothing exercises mesh edges.
    for (int j = 0; j < static_cast<int>(cs::J_Count); ++j) {
        const cs::Vec3 c = joints[static_cast<size_t>(j)];
        const uint32_t base = static_cast<uint32_t>(mesh.vertices.size());
        const float r = 0.05f;
        cs::Vertex v0{}; v0.pos = {c.x + r, c.y, c.z}; v0.normal = {1.0f, 0.0f, 0.0f};
        cs::Vertex v1{}; v1.pos = {c.x - r, c.y, c.z}; v1.normal = {-1.0f, 0.0f, 0.0f};
        cs::Vertex v2{}; v2.pos = {c.x, c.y + r, c.z}; v2.normal = {0.0f, 1.0f, 0.0f};
        cs::Vertex v3{}; v3.pos = {c.x, c.y, c.z + r}; v3.normal = {0.0f, 0.0f, 1.0f};
        mesh.vertices.push_back(v0);
        mesh.vertices.push_back(v1);
        mesh.vertices.push_back(v2);
        mesh.vertices.push_back(v3);

        mesh.indices.push_back(base + 0);
        mesh.indices.push_back(base + 2);
        mesh.indices.push_back(base + 3);
        mesh.indices.push_back(base + 1);
        mesh.indices.push_back(base + 3);
        mesh.indices.push_back(base + 2);
    }
    return mesh;
}

void TestLandmarksSymmetry() {
    const auto landmarks = cs::GenerateHumanoidLandmarks(1.82f);
    assert(std::abs(landmarks[cs::J_Hips].x) < 1e-6f);
    assert(std::abs(landmarks[cs::J_Head].x) < 1e-6f);

    const std::pair<cs::JointId, cs::JointId> pairs[] = {
        {cs::J_Clavicle_L, cs::J_Clavicle_R},
        {cs::J_UpperArm_L, cs::J_UpperArm_R},
        {cs::J_LowerArm_L, cs::J_LowerArm_R},
        {cs::J_Hand_L,     cs::J_Hand_R},
        {cs::J_Thigh_L,    cs::J_Thigh_R},
        {cs::J_Calf_L,     cs::J_Calf_R},
        {cs::J_Foot_L,     cs::J_Foot_R},
        {cs::J_Toe_L,      cs::J_Toe_R},
    };
    for (const auto& [l, r] : pairs) {
        assert(std::abs(landmarks[l].x + landmarks[r].x) < 1e-5f);
        assert(std::abs(landmarks[l].y - landmarks[r].y) < 1e-5f);
        assert(std::abs(landmarks[l].z - landmarks[r].z) < 1e-5f);
    }
}

void TestSkinWeightsAndDeformers() {
    const auto joints = cs::GenerateHumanoidLandmarks(1.78f);
    cs::MeshData restMesh = BuildSimpleHumanoidProxy(joints);

    cs::SkinBinding lastBinding;
    for (int solver = 0; solver < 3; ++solver) {
        const cs::SkinBinding binding = cs::ComputeAutoSkinWeights(restMesh, joints, solver);
        assert(binding.influences.size() == restMesh.vertices.size());
        for (const auto& inf : binding.influences) {
            float sum = 0.0f;
            for (int k = 0; k < 4; ++k) {
                assert(inf.joints[k] < cs::J_Count);
                assert(inf.weights[k] >= 0.0f);
                sum += inf.weights[k];
            }
            assert(std::abs(sum - 1.0f) < 1e-4f);
        }
        lastBinding = binding;
    }

    // Weight brush + preview update sanity check
    cs::ApplyWeightBrush(lastBinding, restMesh, cs::J_UpperArm_L, joints[cs::J_UpperArm_L], 0.2f, 0.5f, 0);
    cs::ApplyWeightBrush(lastBinding, restMesh, cs::J_UpperArm_L, joints[cs::J_UpperArm_L], 0.2f, 0.5f, 1);
    cs::ApplyWeightBrush(lastBinding, restMesh, cs::J_UpperArm_L, joints[cs::J_UpperArm_R], 0.2f, 1.0f, 2);
    cs::ApplyWeightBrush(lastBinding, restMesh, cs::J_UpperArm_L, joints[cs::J_UpperArm_L], -1.0f, 1.0f, 3);
    cs::UpdateWeightPreviewAttribute(restMesh, lastBinding, cs::J_UpperArm_L);
    for (const auto& inf : lastBinding.influences) {
        const float sum = inf.weights[0] + inf.weights[1] + inf.weights[2] + inf.weights[3];
        assert(std::abs(sum - 1.0f) < 1e-4f);
    }

    // Deform with translation + rotation on arm joints
    std::array<cs::Vec3, cs::J_Count> curPos = joints;
    std::array<cs::Quat, cs::J_Count> curRot{};
    for (auto& q : curRot) q = cs::Quat::Identity();

    curPos[cs::J_UpperArm_L].y += 0.12f;
    curRot[cs::J_UpperArm_L] = cs::Quat::FromAxisAngle({0.0f, 0.0f, 1.0f}, 0.8f);
    curPos[cs::J_LowerArm_L].y += 0.22f;
    curRot[cs::J_LowerArm_L] = cs::Quat::FromAxisAngle({1.0f, 0.0f, 0.0f}, 0.6f);

    cs::MeshData lbsOut;
    cs::MeshData dqsOut;
    cs::EvaluateLinearBlendSkinning(restMesh, lastBinding, curPos, curRot, lbsOut);
    cs::EvaluateDualQuatSkinning(restMesh, lastBinding, curPos, curRot, dqsOut);

    assert(lbsOut.vertices.size() == restMesh.vertices.size());
    assert(dqsOut.vertices.size() == restMesh.vertices.size());

    float maxLbsMove = 0.0f;
    float maxDqsMove = 0.0f;
    for (size_t i = 0; i < restMesh.vertices.size(); ++i) {
        assert(IsFinite(lbsOut.vertices[i].pos));
        assert(IsFinite(lbsOut.vertices[i].normal));
        assert(IsFinite(dqsOut.vertices[i].pos));
        assert(IsFinite(dqsOut.vertices[i].normal));
        maxLbsMove = std::max(maxLbsMove, cs::Length(lbsOut.vertices[i].pos - restMesh.vertices[i].pos));
        maxDqsMove = std::max(maxDqsMove, cs::Length(dqsOut.vertices[i].pos - restMesh.vertices[i].pos));
    }
    assert(maxLbsMove > 0.05f);
    assert(maxDqsMove > 0.05f);
}

void TestTwoBoneAndPoseIK() {
    const cs::Vec3 root{0.0f, 1.0f, 0.0f};
    const cs::Vec3 mid{0.0f, 0.55f, 0.05f};
    const cs::Vec3 end{0.0f, 0.1f, 0.0f};
    const float len1 = cs::Length(mid - root);
    const float len2 = cs::Length(end - mid);

    const cs::Vec3 target{0.05f, 0.35f, 0.28f};
    const cs::Vec3 pole{0.0f, 0.6f, 0.8f};
    cs::Vec3 outMid{};
    cs::Vec3 outEnd{};
    cs::SolveTwoBoneIK(root, mid, end, target, pole, outMid, outEnd);

    assert(cs::Length(outEnd - target) < 1e-3f);
    assert(std::abs(cs::Length(outMid - root) - len1) < 1e-3f);
    assert(std::abs(cs::Length(outEnd - outMid) - len2) < 1e-3f);

    // Foot ground lock (lift left foot by bending knee so bone lengths keep ground reachable)
    cs::Pose pose{};
    pose.positions = cs::GenerateHumanoidLandmarks(1.78f);
    pose.leftFootPlanted = true;
    pose.rightFootPlanted = false;
    pose.positions[cs::J_Calf_L] = {0.115f, 0.54f, 0.24f};
    pose.positions[cs::J_Foot_L] = {0.125f, 0.16f, 0.02f};
    pose.positions[cs::J_Toe_L]  = {0.125f, 0.115f, 0.165f};
    pose.positions[cs::J_Foot_R].y = -0.05f;
    cs::ApplyFootGroundLock(pose, 0.0f, 0.07f);
    assert(std::abs(pose.positions[cs::J_Foot_L].y - 0.07f) < 1e-3f);
    assert(pose.positions[cs::J_Foot_R].y >= 0.069f);

    // Look-at aim IK preserves neck-to-head length
    const float headLenBefore = cs::Length(pose.positions[cs::J_Head] - pose.positions[cs::J_Neck]);
    const cs::Vec3 headBefore = pose.positions[cs::J_Head];
    cs::ApplyLookAtAimIK(pose, {1.5f, 1.8f, 2.0f}, 0.8f);
    const float headLenAfter = cs::Length(pose.positions[cs::J_Head] - pose.positions[cs::J_Neck]);
    assert(std::abs(headLenAfter - headLenBefore) < 1e-3f);
    assert(cs::Length(pose.positions[cs::J_Head] - headBefore) > 1e-3f);
}

void TestRetargetContactsRootMotionMirror() {
    const auto srcRest = cs::GenerateHumanoidLandmarks(1.78f);
    const auto dstRest = cs::GenerateHumanoidLandmarks(2.05f);

    cs::Pose srcPose{};
    srcPose.positions = srcRest;
    srcPose.leftFootPlanted = true;
    srcPose.rightFootPlanted = true;

    const cs::Pose retargeted = cs::RetargetPoseByProportion(srcPose, srcRest[cs::J_Hips].y, dstRest[cs::J_Hips].y, dstRest);
    assert(retargeted.leftFootPlanted && retargeted.rightFootPlanted);
    const float srcLegLen = cs::Length(srcRest[cs::J_Calf_L] - srcRest[cs::J_Thigh_L]);
    const float dstLegLen = cs::Length(dstRest[cs::J_Calf_L] - dstRest[cs::J_Thigh_L]);
    const float retLegLen = cs::Length(retargeted.positions[cs::J_Calf_L] - retargeted.positions[cs::J_Thigh_L]);
    assert(dstLegLen > srcLegLen);
    assert(std::abs(retLegLen - dstLegLen) < 1e-3f);

    cs::AnimClip clip;
    clip.name = "Walk";
    clip.fps = 30.0f;
    for (int i = 0; i < 10; ++i) {
        cs::Pose f{};
        f.positions = srcRest;
        const float zRoot = static_cast<float>(i) * 0.1f; // 3.0 m/s forward
        for (auto& p : f.positions) {
            p.z += zRoot;
        }
        // Keep left foot planted on frames 0..4, lifted on 5..9; right foot opposite.
        f.positions[cs::J_Foot_L].y = (i < 5) ? 0.06f : 0.25f;
        f.positions[cs::J_Foot_L].z = (i < 5) ? 0.0f : zRoot + 0.25f;
        f.positions[cs::J_Foot_R].y = (i >= 5) ? 0.06f : 0.25f;
        f.positions[cs::J_Foot_R].z = (i >= 5) ? 0.5f : zRoot - 0.25f;
        clip.frames.push_back(f);
    }

    cs::DetectFootContacts(clip, 0.11f, 0.65f);
    assert(clip.leftContacts.size() == 10);
    assert(clip.rightContacts.size() == 10);
    assert(clip.leftContacts[1] == 1 && clip.leftContacts[8] == 0);
    assert(clip.rightContacts[1] == 0 && clip.rightContacts[8] == 1);

    cs::ExtractRootMotion(clip);
    assert(clip.rootVelocities.size() == 10);
    assert(std::abs(clip.rootVelocities[5].z - 3.0f) < 1e-3f);
    assert(std::abs(clip.rootVelocities[5].y) < 1e-6f);

    const cs::AnimClip mirrored = cs::MirrorClip(clip);
    assert(mirrored.frames.size() == clip.frames.size());
    assert(mirrored.leftContacts == clip.rightContacts);
    assert(mirrored.rightContacts == clip.leftContacts);
    assert(std::abs(mirrored.frames[0].positions[cs::J_Hand_L].x + clip.frames[0].positions[cs::J_Hand_R].x) < 1e-5f);
    assert(std::abs(mirrored.frames[0].positions[cs::J_Foot_L].y - clip.frames[0].positions[cs::J_Foot_R].y) < 1e-5f);
}

} // namespace

int main() {
    TestLandmarksSymmetry();
    TestSkinWeightsAndDeformers();
    TestTwoBoneAndPoseIK();
    TestRetargetContactsRootMotionMirror();
    std::cout << "[rig_anim_tests] All tests passed.\n";
    return 0;
}
