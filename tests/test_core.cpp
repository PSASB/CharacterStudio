#include "../src/anim/PoseLibrary.h"
#include "../src/core/Math.h"
#include "../src/core/ProjectState.h"
#include "../src/motion_matching/Trajectory.h"
#include "../src/rig/Skeleton.h"

#include <cassert>
#include <cmath>
#include <cstdio>
#include <filesystem>

int main() {
    // 1. Skeleton hierarchy sanity
    const auto& skel = cs::GetSkeletonHierarchy();
    assert(skel[0].parent == -1);
    for (int i = 1; i < cs::J_Count; ++i) {
        assert(skel[i].parent >= 0 && skel[i].parent < i);
    }

    // 2. Pose evaluation sanity
    cs::StudioState st;
    st.posePreset = cs::PosePreset::APose;
    const cs::Pose p = cs::EvaluateCharacterPose(st);
    assert(p.positions[cs::J_Head].y > p.positions[cs::J_Chest].y);
    assert(p.positions[cs::J_Chest].y > p.positions[cs::J_Hips].y);
    assert(p.positions[cs::J_Hips].y > p.positions[cs::J_Foot_L].y);

    // 3. Trajectory & cost evaluation sanity
    st.mode = cs::WorkspaceMode::MotionMatch;
    st.steerX = 0.6f;
    st.steerZ = 1.0f;
    const auto arc = cs::EvaluateTrajectoryArc(st);
    assert(arc.back().desiredPos.z > 1.0f);
    const auto cost = cs::EvaluateMotionCost(st);
    assert(cost.totalCost > 0.0f && cost.searchTimeMs < 1.0f);

    // 4. .mmproj save/load round-trip
    const auto tmp = (std::filesystem::temp_directory_path() / "cs_test.mmproj").string();
    st.focalLengthMm = 85.0f;
    st.exposureEv = 0.65f;
    st.boneMapPreset = cs::BoneMapPreset::Mixamo;
    assert(cs::SaveProjectFile(tmp, st));

    cs::StudioState loaded;
    assert(cs::LoadProjectFile(tmp, loaded));
    assert(std::fabs(loaded.focalLengthMm - 85.0f) < 0.01f);
    assert(std::fabs(loaded.exposureEv - 0.65f) < 0.01f);
    assert(loaded.boneMapPreset == cs::BoneMapPreset::Mixamo);
    std::filesystem::remove(tmp);

    std::puts("[CharacterStudio] All headless core tests passed.");
    return 0;
}
