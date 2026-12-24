#pragma once

#include "../core/Math.h"
#include "../rig/Skeleton.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace cs {

// Feature vector layout (18 floats total):
//   [0..7]   Future trajectory positions (x, z) at +0.2s, +0.4s, +0.6s, +1.0s
//   [8..11]  Future trajectory directions (dx, dz) at +0.4s, +1.0s
//   [12..15] Left/Right foot local positions (x, z) relative to root
//   [16..17] Hip planar velocity (vx, vz)
constexpr size_t kFeatureDim = 18;
constexpr std::array<float, 4> kTrajPosOffsetsSec = {0.2f, 0.4f, 0.6f, 1.0f};
constexpr std::array<float, 2> kTrajDirOffsetsSec = {0.4f, 1.0f};

// Bitmask tags for locomotion clip filtering.
namespace MotionTag {
constexpr uint32_t None   = 0u;
constexpr uint32_t Idle   = 1u << 0;
constexpr uint32_t Walk   = 1u << 1;
constexpr uint32_t Run    = 1u << 2;
constexpr uint32_t Turn   = 1u << 3;
constexpr uint32_t Strafe = 1u << 4;
constexpr uint32_t Stop   = 1u << 5;
constexpr uint32_t All    = 0xFFFFFFFFu;
} // namespace MotionTag

struct LocomotionClip {
    std::string name;
    uint32_t tag = MotionTag::All;
    float fps = 30.0f;
    std::vector<Pose> frames;
    std::vector<Vec3> rootVelocities;
    std::vector<uint8_t> leftContact;
    std::vector<uint8_t> rightContact;
};

struct FeatureWeights {
    float trajPos = 1.00f;
    float trajDir = 0.85f;
    float footPos = 0.75f;
    float hipVel  = 0.80f;
};

struct MotionEntry {
    uint32_t clipIdx = 0;
    uint32_t frameIdx = 0;
    uint32_t tag = 0;
};

struct MotionSearchResult {
    uint32_t clipIdx = 0;
    uint32_t frameIdx = 0;
    float totalCost = 0.0f;
    float poseCost = 0.0f;
    float trajCost = 0.0f;
    float velCost = 0.0f;
    float searchTimeMs = 0.0f;
    bool valid = false;
};

// Generates a self-contained procedural locomotion clip library:
// Idle_Loop, Walk_Fwd, Run_Fwd, Run_Turn_L45, Run_Turn_R45, Strafe_L, Strafe_R, Stop_L.
std::vector<LocomotionClip> GenerateProceduralLocomotionLibrary();

// Applies smooth yaw trajectory warping around the hips.
void ApplyTrajectoryWarping(Pose& pose, float desiredYawDelta, float strength);

// Critically damped spring inertialization blender (Daniel Holden style)
// for pop-free transitions between locomotion clips.
class Inertializer {
public:
    explicit Inertializer(float halflifeSec = 0.14f);

    void SetHalflife(float halflifeSec);
    float Halflife() const { return m_halflifeSec; }

    void Reset();
    void TriggerTransition(const Pose& prevPose, const Pose& newPose);
    Pose Update(float dt, const Pose& targetPose);

    float MaxOffsetMagnitude() const;

private:
    float m_halflifeSec = 0.14f;
    bool m_initialized = false;
    std::array<Vec3, J_Count> m_offsetPos{};
    std::array<Vec3, J_Count> m_offsetVel{};
    std::array<Vec3, J_Count> m_prevTargetPos{};
    std::array<Vec3, J_Count> m_prevTargetVel{};
};

// KD-tree accelerated Motion Matching database backed by nanoflann.
class MotionDatabase {
public:
    MotionDatabase();
    ~MotionDatabase();

    MotionDatabase(const MotionDatabase&) = delete;
    MotionDatabase& operator=(const MotionDatabase&) = delete;
    MotionDatabase(MotionDatabase&&) noexcept;
    MotionDatabase& operator=(MotionDatabase&&) noexcept;

    void Clear();
    void BuildDatabase(const std::vector<LocomotionClip>& clips);

    bool IsBuilt() const;
    size_t FrameCount() const { return m_entries.size(); }
    float SampleRateHz() const { return m_sampleRateHz; }

    MotionSearchResult Search(
        const std::array<float, kFeatureDim>& queryRaw,
        const FeatureWeights& weights = {},
        uint32_t tagMask = MotionTag::All) const;

    std::array<float, kFeatureDim> NormalizeFeature(
        const std::array<float, kFeatureDim>& raw) const;

    const std::vector<LocomotionClip>& Clips() const { return m_clips; }
    const std::vector<MotionEntry>& Entries() const { return m_entries; }
    const std::vector<std::array<float, kFeatureDim>>& RawFeatures() const { return m_rawFeatures; }
    const std::vector<std::array<float, kFeatureDim>>& NormalizedFeatures() const { return m_normFeatures; }
    const std::array<float, kFeatureDim>& Mean() const { return m_mean; }
    const std::array<float, kFeatureDim>& StdDev() const { return m_std; }

    const Pose* GetPose(uint32_t clipIdx, uint32_t frameIdx) const;

private:
    struct KdTreeImpl;

    std::vector<LocomotionClip> m_clips;
    std::vector<MotionEntry> m_entries;
    std::vector<std::array<float, kFeatureDim>> m_rawFeatures;
    std::vector<std::array<float, kFeatureDim>> m_normFeatures;
    std::array<float, kFeatureDim> m_mean{};
    std::array<float, kFeatureDim> m_std{};
    float m_sampleRateHz = 30.0f;
    std::unique_ptr<KdTreeImpl> m_kdTree;
};

} // namespace cs
