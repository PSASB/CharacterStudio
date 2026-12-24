#include "MotionDatabase.h"

#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable : 4127)
#endif
#include <nanoflann.hpp>
#ifdef _MSC_VER
#pragma warning(pop)
#endif

#include <algorithm>
#include <chrono>
#include <cmath>
#include <limits>
#include <mutex>

namespace cs {

namespace {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kLn2 = 0.69314718055994530942f;

Vec3 RotateY(const Vec3& p, float angleRad) {
    const float c = std::cos(angleRad);
    const float s = std::sin(angleRad);
    return {p.x * c + p.z * s, p.y, -p.x * s + p.z * c};
}

Pose BuildLocomotionPose(
    float phase,
    float fwdSpeed,
    float latSpeed,
    float yawRate,
    float motionScale) {
    Pose out{};
    const float s = std::sin(phase);
    const float c = std::cos(phase);
    const float strideZ = Clamp(fwdSpeed * 0.085f, -0.40f, 0.42f);
    const float strideX = Clamp(latSpeed * 0.11f, -0.26f, 0.26f);
    const float lift = 0.02f + 0.14f * Clamp(motionScale, 0.0f, 1.2f);
    const float absS = std::abs(s);

    const float hipY = 0.96f - 0.03f * Clamp(motionScale, 0.0f, 1.0f) + absS * 0.04f * motionScale;
    const float torsoLean = Clamp(fwdSpeed * 0.038f, -0.05f, 0.20f);
    const float torsoTwist = s * 0.18f * motionScale;
    const float bank = Clamp(-yawRate * 0.14f - latSpeed * 0.04f, -0.24f, 0.24f);

    const float swingL = std::max(0.0f, c);
    const float swingR = std::max(0.0f, -c);

    const Vec3 ftL{
        0.12f + s * strideX + bank * 0.18f,
        0.07f + swingL * lift,
        s * strideZ
    };
    const Vec3 ftR{
        -0.12f - s * strideX + bank * 0.18f,
        0.07f + swingR * lift,
        -s * strideZ
    };
    const Vec3 knL{
        0.125f + s * strideX * 0.45f + bank * 0.12f,
        0.50f + swingL * lift * 0.55f,
        0.05f + s * strideZ * 0.48f
    };
    const Vec3 knR{
        -0.125f - s * strideX * 0.45f + bank * 0.12f,
        0.50f + swingR * lift * 0.55f,
        0.05f - s * strideZ * 0.48f
    };

    const Vec3 hips{bank * 0.08f, hipY, 0.0f};
    const Vec3 spine01{bank * 0.20f, hipY + 0.17f, torsoLean * 0.25f};
    const Vec3 spine02{bank * 0.34f, hipY + 0.34f, torsoLean * 0.50f};
    const Vec3 chest{bank * 0.45f, hipY + 0.48f, torsoLean * 0.70f};
    const Vec3 neck{bank * 0.52f, hipY + 0.60f, torsoLean * 0.82f};
    const Vec3 head{bank * 0.55f, hipY + 0.75f, torsoLean * 0.90f};

    auto twistOffset = [&](const Vec3& v) {
        return RotateY(v - chest, torsoTwist) + chest;
    };

    const float armSwing = Clamp(fwdSpeed * 0.065f, 0.0f, 0.30f);

    out.positions[J_Hips]       = hips;
    out.positions[J_Spine01]    = spine01;
    out.positions[J_Spine02]    = spine02;
    out.positions[J_Chest]      = chest;
    out.positions[J_Neck]       = neck;
    out.positions[J_Head]       = head;
    out.positions[J_Clavicle_L] = twistOffset({chest.x + 0.09f, chest.y + 0.01f, chest.z + 0.01f});
    out.positions[J_Clavicle_R] = twistOffset({chest.x - 0.09f, chest.y + 0.01f, chest.z + 0.01f});
    out.positions[J_UpperArm_L] = twistOffset({chest.x + 0.20f, chest.y - 0.01f, chest.z});
    out.positions[J_UpperArm_R] = twistOffset({chest.x - 0.20f, chest.y - 0.01f, chest.z});
    out.positions[J_LowerArm_L] = twistOffset({chest.x + 0.26f, 1.18f, -0.04f - s * armSwing * 0.6f});
    out.positions[J_LowerArm_R] = twistOffset({chest.x - 0.26f, 1.18f, -0.04f + s * armSwing * 0.6f});
    out.positions[J_Hand_L]     = twistOffset({chest.x + 0.24f, 1.04f + std::max(0.0f, -s) * 0.12f * motionScale, 0.10f - s * armSwing});
    out.positions[J_Hand_R]     = twistOffset({chest.x - 0.24f, 1.04f + std::max(0.0f, s) * 0.12f * motionScale, 0.10f + s * armSwing});
    out.positions[J_Thigh_L]    = {hips.x + 0.105f, hipY - 0.04f, 0.0f};
    out.positions[J_Thigh_R]    = {hips.x - 0.105f, hipY - 0.04f, 0.0f};
    out.positions[J_Calf_L]     = knL;
    out.positions[J_Calf_R]     = knR;
    out.positions[J_Foot_L]     = ftL;
    out.positions[J_Foot_R]     = ftR;
    out.positions[J_Toe_L]      = {ftL.x, std::max(0.02f, ftL.y - 0.04f), ftL.z + 0.14f};
    out.positions[J_Toe_R]      = {ftR.x, std::max(0.02f, ftR.y - 0.04f), ftR.z + 0.14f};

    out.leftFootPlanted = (ftL.y < 0.105f);
    out.rightFootPlanted = (ftR.y < 0.105f);
    out.speedMps = std::hypot(fwdSpeed, latSpeed);
    return out;
}

LocomotionClip MakeCyclicClip(
    const char* name,
    uint32_t tag,
    int frameCount,
    float fps,
    float cycleHz,
    float fwdSpeed,
    float latSpeed,
    float yawRate,
    float motionScale) {
    LocomotionClip clip;
    clip.name = name;
    clip.tag = tag;
    clip.fps = fps;
    clip.frames.reserve(static_cast<size_t>(frameCount));
    clip.rootVelocities.reserve(static_cast<size_t>(frameCount));
    clip.leftContact.reserve(static_cast<size_t>(frameCount));
    clip.rightContact.reserve(static_cast<size_t>(frameCount));

    const float dt = 1.0f / fps;
    for (int i = 0; i < frameCount; ++i) {
        const float t = static_cast<float>(i) * dt;
        const float phase = t * cycleHz * 2.0f * kPi;
        const Pose p = BuildLocomotionPose(phase, fwdSpeed, latSpeed, yawRate, motionScale);
        clip.frames.push_back(p);
        // Encode planar velocity (x, y=yawRate, z) in rootVelocities so turning curves integrate naturally.
        clip.rootVelocities.push_back({latSpeed, yawRate, fwdSpeed});
        clip.leftContact.push_back(p.leftFootPlanted ? 1u : 0u);
        clip.rightContact.push_back(p.rightFootPlanted ? 1u : 0u);
    }
    return clip;
}

LocomotionClip MakeStopClip(const char* name, uint32_t tag, int frameCount, float fps, float initialFwdSpeed) {
    LocomotionClip clip;
    clip.name = name;
    clip.tag = tag;
    clip.fps = fps;
    clip.frames.reserve(static_cast<size_t>(frameCount));
    clip.rootVelocities.reserve(static_cast<size_t>(frameCount));
    clip.leftContact.reserve(static_cast<size_t>(frameCount));
    clip.rightContact.reserve(static_cast<size_t>(frameCount));

    const float dt = 1.0f / fps;
    float phase = 0.0f;
    for (int i = 0; i < frameCount; ++i) {
        const float alpha = (frameCount > 1)
            ? static_cast<float>(i) / static_cast<float>(frameCount - 1)
            : 1.0f;
        const float decel = std::max(0.0f, 1.0f - alpha);
        const float smooth = decel * decel;
        const float fwdSpeed = initialFwdSpeed * smooth;
        phase += dt * (1.5f * smooth) * 2.0f * kPi;

        const Pose p = BuildLocomotionPose(phase, fwdSpeed, 0.0f, 0.0f, smooth * 0.9f);
        clip.frames.push_back(p);
        clip.rootVelocities.push_back({0.0f, 0.0f, fwdSpeed});
        clip.leftContact.push_back(p.leftFootPlanted ? 1u : 0u);
        clip.rightContact.push_back(p.rightFootPlanted ? 1u : 0u);
    }
    return clip;
}

struct TrajectoryPoint {
    float x = 0.0f;
    float z = 0.0f;
    float yaw = 0.0f;
};

TrajectoryPoint IntegrateFuturePoint(const LocomotionClip& clip, size_t startFrame, float horizonSec, bool loops) {
    TrajectoryPoint pt{};
    if (clip.rootVelocities.empty() || clip.fps <= 0.0f) {
        return pt;
    }

    const float dt = 1.0f / clip.fps;
    const size_t n = clip.rootVelocities.size();
    const int steps = std::max(0, static_cast<int>(std::ceil(horizonSec * clip.fps)));
    float remaining = horizonSec;

    for (int s = 0; s < steps && remaining > 0.0f; ++s) {
        const float stepDt = std::min(dt, remaining);
        size_t idx = startFrame + static_cast<size_t>(s);
        if (loops) {
            idx %= n;
        } else if (idx >= n) {
            idx = n - 1;
        }

        const Vec3 rv = clip.rootVelocities[idx]; // x=lat, y=yawRate, z=fwd
        const float cosY = std::cos(pt.yaw);
        const float sinY = std::sin(pt.yaw);
        const float worldVx = rv.x * cosY + rv.z * sinY;
        const float worldVz = -rv.x * sinY + rv.z * cosY;

        pt.x += worldVx * stepDt;
        pt.z += worldVz * stepDt;
        pt.yaw += rv.y * stepDt;
        remaining -= stepDt;
    }
    return pt;
}

std::array<float, kFeatureDim> ExtractFrameFeature(const LocomotionClip& clip, size_t frameIdx) {
    std::array<float, kFeatureDim> feat{};
    const bool loops = ((clip.tag & MotionTag::Stop) == 0u);

    // [0..7] Future trajectory pos (x, z) at +0.2s, +0.4s, +0.6s, +1.0s
    for (size_t i = 0; i < kTrajPosOffsetsSec.size(); ++i) {
        const TrajectoryPoint p = IntegrateFuturePoint(clip, frameIdx, kTrajPosOffsetsSec[i], loops);
        feat[i * 2 + 0] = p.x;
        feat[i * 2 + 1] = p.z;
    }

    // [8..11] Future trajectory dir (dx, dz) at +0.4s, +1.0s
    for (size_t i = 0; i < kTrajDirOffsetsSec.size(); ++i) {
        const TrajectoryPoint p = IntegrateFuturePoint(clip, frameIdx, kTrajDirOffsetsSec[i], loops);
        feat[8 + i * 2 + 0] = std::sin(p.yaw);
        feat[8 + i * 2 + 1] = std::cos(p.yaw);
    }

    // [12..15] Left/Right foot local pos (x, z) relative to hips
    const Pose& pose = clip.frames[frameIdx];
    const Vec3 hips = pose.positions[J_Hips];
    const Vec3 footL = pose.positions[J_Foot_L];
    const Vec3 footR = pose.positions[J_Foot_R];
    feat[12] = footL.x - hips.x;
    feat[13] = footL.z - hips.z;
    feat[14] = footR.x - hips.x;
    feat[15] = footR.z - hips.z;

    // [16..17] Hip planar velocity (vx, vz)
    if (frameIdx < clip.rootVelocities.size()) {
        const Vec3 rv = clip.rootVelocities[frameIdx];
        feat[16] = rv.x;
        feat[17] = rv.z;
    }

    return feat;
}

std::array<float, kFeatureDim> ExpandWeights(const FeatureWeights& w) {
    const float wPos = std::max(0.0f, w.trajPos);
    const float wDir = std::max(0.0f, w.trajDir);
    const float wFoot = std::max(0.0f, w.footPos);
    const float wVel = std::max(0.0f, w.hipVel);
    return {{
        wPos, wPos, wPos, wPos, wPos, wPos, wPos, wPos,
        wDir, wDir, wDir, wDir,
        wFoot, wFoot, wFoot, wFoot,
        wVel, wVel
    }};
}

// nanoflann point-cloud adaptor storing normalized 18D feature vectors.
struct FeatureCloud {
    const std::vector<std::array<float, kFeatureDim>>* points = nullptr;
    const std::vector<MotionEntry>* entries = nullptr;
    mutable std::array<float, kFeatureDim> activeWeightsSq{};
    mutable std::mutex searchMutex;

    size_t kdtree_get_point_count() const {
        return points ? points->size() : 0;
    }

    float kdtree_get_pt(const size_t idx, const size_t dim) const {
        return (*points)[idx][dim];
    }

    template <class BBOX>
    bool kdtree_get_bbox(BBOX& /*bb*/) const {
        return false;
    }
};

// Custom weighted L2 metric adaptor for nanoflann.
// Because KD-tree bounding boxes store raw unweighted min/max bounds per axis,
// multiplying per-axis squared differences by activeWeightsSq[dim] remains an
// exact admissible lower bound for any non-negative runtime weights.
struct WeightedL2Adaptor {
    using ElementType = float;
    using DistanceType = float;

    const FeatureCloud& data_source;

    explicit WeightedL2Adaptor(const FeatureCloud& ds) : data_source(ds) {}

    DistanceType evalMetric(
        const float* a, const size_t b_idx, size_t size) const {
        DistanceType result = 0.0f;
        for (size_t d = 0; d < size; ++d) {
            const float diff = a[d] - data_source.kdtree_get_pt(b_idx, d);
            result += data_source.activeWeightsSq[d] * diff * diff;
        }
        return result;
    }

    template <typename U, typename V>
    DistanceType accum_dist(const U a, const V b, const size_t dim) const {
        const float diff = static_cast<float>(a) - static_cast<float>(b);
        return data_source.activeWeightsSq[dim] * diff * diff;
    }
};

// Single-best result set that enforces clip tagMask filtering directly inside
// nanoflann KD-tree traversal.
struct TagFilteredBestResultSet {
    using DistanceType = float;
    using IndexType = size_t;
    using CountType = size_t;

    const std::vector<MotionEntry>& entries;
    uint32_t tagMask = MotionTag::All;
    size_t bestIndex = 0;
    float bestDist = std::numeric_limits<float>::max();
    bool found = false;

    TagFilteredBestResultSet(const std::vector<MotionEntry>& e, uint32_t mask)
        : entries(e), tagMask(mask) {}

    size_t size() const noexcept { return found ? 1u : 0u; }
    bool empty() const noexcept { return !found; }
    bool full() const noexcept { return found; }

    bool addPoint(float dist, size_t index) {
        if ((entries[index].tag & tagMask) == 0u) {
            return true;
        }
        if (!found || dist < bestDist) {
            bestDist = dist;
            bestIndex = index;
            found = true;
        }
        return true;
    }

    float worstDist() const noexcept {
        return found ? bestDist : std::numeric_limits<float>::max();
    }

    void sort() noexcept {}
};

} // namespace

struct MotionDatabase::KdTreeImpl {
    using TreeType = nanoflann::KDTreeSingleIndexAdaptor<
        WeightedL2Adaptor,
        FeatureCloud,
        static_cast<int>(kFeatureDim),
        size_t>;

    FeatureCloud cloud;
    std::unique_ptr<TreeType> index;
};

std::vector<LocomotionClip> GenerateProceduralLocomotionLibrary() {
    std::vector<LocomotionClip> lib;
    lib.reserve(8);
    constexpr float kFps = 30.0f;

    lib.push_back(MakeCyclicClip("Idle_Loop",    MotionTag::Idle,                         60, kFps, 0.35f, 0.0f,  0.0f,  0.0f,  0.05f));
    lib.push_back(MakeCyclicClip("Walk_Fwd",     MotionTag::Walk,                         36, kFps, 0.90f, 1.55f, 0.0f,  0.0f,  0.50f));
    lib.push_back(MakeCyclicClip("Run_Fwd",      MotionTag::Run,                          24, kFps, 1.45f, 4.20f, 0.0f,  0.0f,  1.00f));
    lib.push_back(MakeCyclicClip("Run_Turn_L45", MotionTag::Run | MotionTag::Turn,        28, kFps, 1.40f, 3.90f, 0.0f,  0.78f, 1.00f));
    lib.push_back(MakeCyclicClip("Run_Turn_R45", MotionTag::Run | MotionTag::Turn,        28, kFps, 1.40f, 3.90f, 0.0f, -0.78f, 1.00f));
    lib.push_back(MakeCyclicClip("Strafe_L",     MotionTag::Walk | MotionTag::Strafe,     30, kFps, 1.10f, 0.25f, 2.30f, 0.0f,  0.75f));
    lib.push_back(MakeCyclicClip("Strafe_R",     MotionTag::Walk | MotionTag::Strafe,     30, kFps, 1.10f, 0.25f,-2.30f, 0.0f,  0.75f));
    lib.push_back(MakeStopClip  ("Stop_L",       MotionTag::Stop,                         24, kFps, 3.80f));

    return lib;
}

void ApplyTrajectoryWarping(Pose& pose, float desiredYawDelta, float strength) {
    const float clampedStrength = Clamp(strength, 0.0f, 1.0f);
    const float angle = Clamp(desiredYawDelta, -kPi, kPi) * clampedStrength;
    if (std::abs(angle) < 1e-6f) {
        return;
    }

    const Vec3 pivot = pose.positions[J_Hips];
    for (int j = 0; j < J_Count; ++j) {
        if (j == J_Hips) {
            continue;
        }
        pose.positions[j] = RotateY(pose.positions[j] - pivot, angle) + pivot;
    }
}

Inertializer::Inertializer(float halflifeSec)
    : m_halflifeSec(std::max(1e-4f, halflifeSec)) {}

void Inertializer::SetHalflife(float halflifeSec) {
    m_halflifeSec = std::max(1e-4f, halflifeSec);
}

void Inertializer::Reset() {
    m_initialized = false;
    m_offsetPos.fill({});
    m_offsetVel.fill({});
    m_prevTargetPos.fill({});
    m_prevTargetVel.fill({});
}

void Inertializer::TriggerTransition(const Pose& prevPose, const Pose& newPose) {
    for (int j = 0; j < J_Count; ++j) {
        const Vec3 prevOut = prevPose.positions[j];
        const Vec3 nextTgt = newPose.positions[j];
        m_offsetPos[j] = prevOut - nextTgt;
        // Carry over prior target velocity smoothly (clamped against spikes).
        Vec3 vel = m_initialized ? m_prevTargetVel[j] : Vec3{};
        const float mag = Length(vel);
        if (!std::isfinite(mag) || mag > 20.0f) {
            vel = {};
        }
        m_offsetVel[j] = vel;
        m_prevTargetPos[j] = nextTgt;
    }
    m_initialized = true;
}

Pose Inertializer::Update(float dt, const Pose& targetPose) {
    Pose out = targetPose;
    const float safeDt = std::max(0.0f, std::min(dt, 0.25f));

    if (!m_initialized) {
        m_prevTargetPos = targetPose.positions;
        m_prevTargetVel.fill({});
        m_initialized = true;
        return out;
    }

    // Daniel Holden's critically damped spring decay:
    //   y = 4 * ln(2) / halflife,  halfY = y / 2
    //   j0 = x,  j1 = v + x * halfY
    //   eydt = exp(-halfY * dt)
    //   x' = eydt * (j0 + j1 * dt)
    //   v' = eydt * (v - j1 * halfY * dt)
    const float halfY = (2.0f * kLn2) / std::max(m_halflifeSec, 1e-4f);
    const float eydt = std::exp(-halfY * safeDt);

    for (int j = 0; j < J_Count; ++j) {
        const Vec3 x = m_offsetPos[j];
        const Vec3 v = m_offsetVel[j];
        const Vec3 j0 = x;
        const Vec3 j1 = v + x * halfY;

        const Vec3 nextX = (j0 + j1 * safeDt) * eydt;
        const Vec3 nextV = (v - j1 * (halfY * safeDt)) * eydt;

        m_offsetPos[j] = (std::isfinite(nextX.x) && std::isfinite(nextX.y) && std::isfinite(nextX.z)) ? nextX : Vec3{};
        m_offsetVel[j] = (std::isfinite(nextV.x) && std::isfinite(nextV.y) && std::isfinite(nextV.z)) ? nextV : Vec3{};

        out.positions[j] = targetPose.positions[j] + m_offsetPos[j];

        if (safeDt > 1e-5f) {
            m_prevTargetVel[j] = (targetPose.positions[j] - m_prevTargetPos[j]) / safeDt;
        }
        m_prevTargetPos[j] = targetPose.positions[j];
    }

    return out;
}

float Inertializer::MaxOffsetMagnitude() const {
    float maxMag = 0.0f;
    for (int j = 0; j < J_Count; ++j) {
        maxMag = std::max(maxMag, Length(m_offsetPos[j]));
    }
    return maxMag;
}

MotionDatabase::MotionDatabase() = default;
MotionDatabase::~MotionDatabase() = default;
MotionDatabase::MotionDatabase(MotionDatabase&&) noexcept = default;
MotionDatabase& MotionDatabase::operator=(MotionDatabase&&) noexcept = default;

void MotionDatabase::Clear() {
    m_clips.clear();
    m_entries.clear();
    m_rawFeatures.clear();
    m_normFeatures.clear();
    m_mean.fill(0.0f);
    m_std.fill(1.0f);
    m_sampleRateHz = 30.0f;
    m_kdTree.reset();
}

bool MotionDatabase::IsBuilt() const {
    return m_kdTree != nullptr && m_kdTree->index != nullptr && !m_entries.empty();
}

void MotionDatabase::BuildDatabase(const std::vector<LocomotionClip>& clips) {
    Clear();
    m_clips = clips;
    if (m_clips.empty()) {
        return;
    }

    m_sampleRateHz = (m_clips.front().fps > 0.0f) ? m_clips.front().fps : 30.0f;

    // 1. Extract raw features for every valid frame across all clips.
    for (size_t c = 0; c < m_clips.size(); ++c) {
        const LocomotionClip& clip = m_clips[c];
        for (size_t f = 0; f < clip.frames.size(); ++f) {
            m_entries.push_back({static_cast<uint32_t>(c), static_cast<uint32_t>(f), clip.tag});
            m_rawFeatures.push_back(ExtractFrameFeature(clip, f));
        }
    }

    if (m_entries.empty()) {
        return;
    }

    // 2. Compute per-dimension mean and standard deviation.
    const double invN = 1.0 / static_cast<double>(m_rawFeatures.size());
    std::array<double, kFeatureDim> sum{};
    std::array<double, kFeatureDim> sumSq{};

    for (const auto& feat : m_rawFeatures) {
        for (size_t d = 0; d < kFeatureDim; ++d) {
            const double val = static_cast<double>(feat[d]);
            sum[d] += val;
            sumSq[d] += val * val;
        }
    }

    for (size_t d = 0; d < kFeatureDim; ++d) {
        const double meanD = sum[d] * invN;
        const double varD = std::max(0.0, sumSq[d] * invN - meanD * meanD);
        const double stdD = std::sqrt(varD);
        m_mean[d] = static_cast<float>(meanD);
        m_std[d] = (stdD < 1e-4) ? 1.0f : static_cast<float>(stdD);
    }

    // 3. Normalize all features.
    m_normFeatures.resize(m_rawFeatures.size());
    for (size_t i = 0; i < m_rawFeatures.size(); ++i) {
        m_normFeatures[i] = NormalizeFeature(m_rawFeatures[i]);
    }

    // 4. Build nanoflann KD-tree over normalized features.
    m_kdTree = std::make_unique<KdTreeImpl>();
    m_kdTree->cloud.points = &m_normFeatures;
    m_kdTree->cloud.entries = &m_entries;
    m_kdTree->cloud.activeWeightsSq.fill(1.0f);

    nanoflann::KDTreeSingleIndexAdaptorParams params(10);
    m_kdTree->index = std::make_unique<KdTreeImpl::TreeType>(
        static_cast<int>(kFeatureDim),
        m_kdTree->cloud,
        params);
    m_kdTree->index->buildIndex();
}

std::array<float, kFeatureDim> MotionDatabase::NormalizeFeature(
    const std::array<float, kFeatureDim>& raw) const {
    std::array<float, kFeatureDim> out{};
    for (size_t d = 0; d < kFeatureDim; ++d) {
        const float denom = (m_std[d] < 1e-5f) ? 1.0f : m_std[d];
        out[d] = (raw[d] - m_mean[d]) / denom;
    }
    return out;
}

MotionSearchResult MotionDatabase::Search(
    const std::array<float, kFeatureDim>& queryRaw,
    const FeatureWeights& weights,
    uint32_t tagMask) const {
    MotionSearchResult res{};
    if (!IsBuilt()) {
        return res;
    }

    const auto t0 = std::chrono::steady_clock::now();

    const std::array<float, kFeatureDim> qNorm = NormalizeFeature(queryRaw);
    const std::array<float, kFeatureDim> wExp = ExpandWeights(weights);
    std::array<float, kFeatureDim> wSq{};
    for (size_t d = 0; d < kFeatureDim; ++d) {
        wSq[d] = wExp[d] * wExp[d];
    }

    TagFilteredBestResultSet resultSet(m_entries, tagMask);
    {
        std::lock_guard<std::mutex> lock(m_kdTree->cloud.searchMutex);
        m_kdTree->cloud.activeWeightsSq = wSq;
        nanoflann::SearchParameters searchParams{};
        m_kdTree->index->findNeighbors(resultSet, qNorm.data(), searchParams);
    }

    const auto t1 = std::chrono::steady_clock::now();
    res.searchTimeMs = std::chrono::duration<float, std::milli>(t1 - t0).count();

    if (!resultSet.found) {
        return res;
    }

    const size_t idx = resultSet.bestIndex;
    const MotionEntry& entry = m_entries[idx];
    const auto& fNorm = m_normFeatures[idx];

    float trajCost = 0.0f;
    float poseCost = 0.0f;
    float velCost = 0.0f;

    for (size_t d = 0; d < 12; ++d) {
        const float diff = qNorm[d] - fNorm[d];
        trajCost += wSq[d] * diff * diff;
    }
    for (size_t d = 12; d < 16; ++d) {
        const float diff = qNorm[d] - fNorm[d];
        poseCost += wSq[d] * diff * diff;
    }
    for (size_t d = 16; d < kFeatureDim; ++d) {
        const float diff = qNorm[d] - fNorm[d];
        velCost += wSq[d] * diff * diff;
    }

    res.clipIdx = entry.clipIdx;
    res.frameIdx = entry.frameIdx;
    res.trajCost = trajCost;
    res.poseCost = poseCost;
    res.velCost = velCost;
    res.totalCost = trajCost + poseCost + velCost;
    res.valid = true;
    return res;
}

const Pose* MotionDatabase::GetPose(uint32_t clipIdx, uint32_t frameIdx) const {
    if (clipIdx >= m_clips.size()) {
        return nullptr;
    }
    const auto& frames = m_clips[clipIdx].frames;
    if (frameIdx >= frames.size()) {
        return nullptr;
    }
    return &frames[frameIdx];
}

} // namespace cs
