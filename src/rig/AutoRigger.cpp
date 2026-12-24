#include "AutoRigger.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <vector>

namespace cs {
namespace {

constexpr int kJointCount = static_cast<int>(J_Count);

int MirrorJointIndex(int j) {
    switch (j) {
        case J_Clavicle_L: return J_Clavicle_R;
        case J_Clavicle_R: return J_Clavicle_L;
        case J_UpperArm_L: return J_UpperArm_R;
        case J_UpperArm_R: return J_UpperArm_L;
        case J_LowerArm_L: return J_LowerArm_R;
        case J_LowerArm_R: return J_LowerArm_L;
        case J_Hand_L:     return J_Hand_R;
        case J_Hand_R:     return J_Hand_L;
        case J_Thigh_L:    return J_Thigh_R;
        case J_Thigh_R:    return J_Thigh_L;
        case J_Calf_L:     return J_Calf_R;
        case J_Calf_R:     return J_Calf_L;
        case J_Foot_L:     return J_Foot_R;
        case J_Foot_R:     return J_Foot_L;
        case J_Toe_L:      return J_Toe_R;
        case J_Toe_R:      return J_Toe_L;
        default:           return j;
    }
}

bool IsFiniteVec3(const Vec3& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

bool IsArmJoint(int j) {
    return j == J_UpperArm_L || j == J_LowerArm_L || j == J_Hand_L ||
           j == J_UpperArm_R || j == J_LowerArm_R || j == J_Hand_R;
}

bool IsTorsoJoint(int j) {
    return j == J_Hips || j == J_Spine01 || j == J_Spine02 ||
           j == J_Chest || j == J_Neck || j == J_Head;
}

bool IsLeftLegJoint(int j) {
    return j == J_Thigh_L || j == J_Calf_L || j == J_Foot_L || j == J_Toe_L;
}

bool IsRightLegJoint(int j) {
    return j == J_Thigh_R || j == J_Calf_R || j == J_Foot_R || j == J_Toe_R;
}

bool IsLeftArmJoint(int j) {
    return j == J_Clavicle_L || j == J_UpperArm_L || j == J_LowerArm_L || j == J_Hand_L;
}

bool IsRightArmJoint(int j) {
    return j == J_Clavicle_R || j == J_UpperArm_R || j == J_LowerArm_R || j == J_Hand_R;
}

float PointToSegmentDist(const Vec3& p, const Vec3& a, const Vec3& b) {
    const Vec3 ab = b - a;
    const float abLenSq = Dot(ab, ab);
    if (abLenSq < 1e-10f) {
        return Length(p - a);
    }
    const float t = Clamp(Dot(p - a, ab) / abLenSq, 0.0f, 1.0f);
    const Vec3 closest = a + ab * t;
    return Length(p - closest);
}

struct BoneSegment {
    Vec3 a;
    Vec3 b;
};

std::array<BoneSegment, J_Count> BuildBoneSegments(const std::array<Vec3, J_Count>& joints) {
    std::array<BoneSegment, J_Count> segs{};
    auto setSeg = [&](int j, int targetChild) {
        segs[static_cast<size_t>(j)] = {joints[static_cast<size_t>(j)], joints[static_cast<size_t>(targetChild)]};
    };
    auto setLeaf = [&](int j, int parent, float extScale) {
        const Vec3 p = joints[static_cast<size_t>(parent)];
        const Vec3 c = joints[static_cast<size_t>(j)];
        segs[static_cast<size_t>(j)] = {c, c + (c - p) * extScale};
    };

    setSeg(J_Hips, J_Spine01);
    setSeg(J_Spine01, J_Spine02);
    setSeg(J_Spine02, J_Chest);
    setSeg(J_Chest, J_Neck);
    setSeg(J_Neck, J_Head);
    setLeaf(J_Head, J_Neck, 0.45f);

    setSeg(J_Clavicle_L, J_UpperArm_L);
    setSeg(J_Clavicle_R, J_UpperArm_R);
    setSeg(J_UpperArm_L, J_LowerArm_L);
    setSeg(J_UpperArm_R, J_LowerArm_R);
    setSeg(J_LowerArm_L, J_Hand_L);
    setSeg(J_LowerArm_R, J_Hand_R);
    setLeaf(J_Hand_L, J_LowerArm_L, 0.35f);
    setLeaf(J_Hand_R, J_LowerArm_R, 0.35f);

    setSeg(J_Thigh_L, J_Calf_L);
    setSeg(J_Thigh_R, J_Calf_R);
    setSeg(J_Calf_L, J_Foot_L);
    setSeg(J_Calf_R, J_Foot_R);
    setSeg(J_Foot_L, J_Toe_L);
    setSeg(J_Foot_R, J_Toe_R);
    setLeaf(J_Toe_L, J_Foot_L, 0.25f);
    setLeaf(J_Toe_R, J_Foot_R, 0.25f);
    return segs;
}

SkinInfluence PackTop4Normalized(const std::array<float, J_Count>& fullWeights, int fallbackJoint) {
    std::array<int, J_Count> order{};
    for (int j = 0; j < kJointCount; ++j) {
        order[static_cast<size_t>(j)] = j;
    }
    std::partial_sort(
        order.begin(),
        order.begin() + 4,
        order.end(),
        [&](int a, int b) {
            const float wa = std::max(0.0f, fullWeights[static_cast<size_t>(a)]);
            const float wb = std::max(0.0f, fullWeights[static_cast<size_t>(b)]);
            if (wa != wb) return wa > wb;
            return a < b;
        });

    SkinInfluence out{};
    float sum = 0.0f;
    for (int k = 0; k < 4; ++k) {
        const int j = order[static_cast<size_t>(k)];
        const float w = std::max(0.0f, fullWeights[static_cast<size_t>(j)]);
        out.joints[k] = static_cast<uint16_t>(j);
        out.weights[k] = std::isfinite(w) ? w : 0.0f;
        sum += out.weights[k];
    }

    if (sum < 1e-8f) {
        const int clamped = (fallbackJoint >= 0 && fallbackJoint < kJointCount) ? fallbackJoint : 0;
        out.joints[0] = static_cast<uint16_t>(clamped);
        out.weights[0] = 1.0f;
        out.joints[1] = out.joints[2] = out.joints[3] = 0;
        out.weights[1] = out.weights[2] = out.weights[3] = 0.0f;
        return out;
    }

    const float inv = 1.0f / sum;
    for (int k = 0; k < 4; ++k) {
        out.weights[k] *= inv;
    }
    return out;
}

std::array<float, J_Count> UnpackInfluence(const SkinInfluence& inf) {
    std::array<float, J_Count> w{};
    for (int k = 0; k < 4; ++k) {
        const int j = static_cast<int>(inf.joints[k]);
        if (j >= 0 && j < kJointCount) {
            w[static_cast<size_t>(j)] += std::max(0.0f, inf.weights[k]);
        }
    }
    return w;
}

void NormalizeFullWeights(std::array<float, J_Count>& w, int fallbackJoint) {
    float sum = 0.0f;
    for (int j = 0; j < kJointCount; ++j) {
        float val = w[static_cast<size_t>(j)];
        if (!std::isfinite(val) || val < 0.0f) val = 0.0f;
        w[static_cast<size_t>(j)] = val;
        sum += val;
    }
    if (sum < 1e-8f) {
        w.fill(0.0f);
        const int clamped = (fallbackJoint >= 0 && fallbackJoint < kJointCount) ? fallbackJoint : 0;
        w[static_cast<size_t>(clamped)] = 1.0f;
        return;
    }
    const float inv = 1.0f / sum;
    for (int j = 0; j < kJointCount; ++j) {
        w[static_cast<size_t>(j)] *= inv;
    }
}

std::vector<std::vector<uint32_t>> BuildVertexAdjacency(const MeshData& mesh) {
    const size_t vertCount = mesh.vertices.size();
    std::vector<std::vector<uint32_t>> adj(vertCount);
    const size_t triCount = mesh.indices.size() / 3;
    for (size_t t = 0; t < triCount; ++t) {
        const uint32_t i0 = mesh.indices[t * 3 + 0];
        const uint32_t i1 = mesh.indices[t * 3 + 1];
        const uint32_t i2 = mesh.indices[t * 3 + 2];
        if (i0 >= vertCount || i1 >= vertCount || i2 >= vertCount) continue;

        auto addEdge = [&](uint32_t a, uint32_t b) {
            if (a == b) return;
            adj[a].push_back(b);
            adj[b].push_back(a);
        };
        addEdge(i0, i1);
        addEdge(i1, i2);
        addEdge(i2, i0);
    }

    for (auto& list : adj) {
        std::sort(list.begin(), list.end());
        list.erase(std::unique(list.begin(), list.end()), list.end());
    }
    return adj;
}

std::array<float, J_Count> ComputeVertexInitialWeights(
    const Vec3& p,
    const std::array<BoneSegment, J_Count>& segs,
    const std::array<Vec3, J_Count>& joints,
    float heightScale,
    int solverMode,
    int& outNearestJoint) {

    const float shoulderX = std::max(0.05f, std::abs(joints[J_UpperArm_L].x));
    const float hipY = joints[J_Hips].y;
    const float chestY = joints[J_Chest].y;
    const float legSepMargin = 0.015f * heightScale;
    const float torsoHalfW = shoulderX * 0.78f;

    const bool clearlyInTorsoCore =
        (std::abs(p.x) < torsoHalfW) &&
        (p.y < chestY + 0.04f * heightScale) &&
        (p.y > hipY - 0.14f * heightScale);
    const bool clearlyInArmBand =
        (std::abs(p.x) > shoulderX * 1.12f) &&
        (p.y > hipY - 0.25f * heightScale) &&
        (p.y < chestY + 0.12f * heightScale);

    std::array<float, J_Count> weights{};
    float bestDist = std::numeric_limits<float>::max();
    outNearestJoint = 0;

    const float eps = (0.032f * heightScale) * (0.032f * heightScale);
    const float sigma = std::max(0.025f, 0.085f * heightScale);
    const float invTwoSigmaSq = 1.0f / (2.0f * sigma * sigma);

    for (int j = 0; j < kJointCount; ++j) {
        const BoneSegment& seg = segs[static_cast<size_t>(j)];
        float d = PointToSegmentDist(p, seg.a, seg.b);

        // Apply arm <-> torso and L <-> R separation heuristics for modes 0 and 1.
        if (solverMode == 0 || solverMode == 1) {
            if (clearlyInTorsoCore && IsArmJoint(j)) {
                d += 0.35f * heightScale;
            } else if (clearlyInArmBand && IsTorsoJoint(j)) {
                d += 0.35f * heightScale;
            }

            if (p.x > legSepMargin && IsRightLegJoint(j)) {
                d += 0.25f * heightScale;
            } else if (p.x < -legSepMargin && IsLeftLegJoint(j)) {
                d += 0.25f * heightScale;
            }

            if (p.x > shoulderX * 0.5f && IsRightArmJoint(j)) {
                d += 0.40f * heightScale;
            } else if (p.x < -shoulderX * 0.5f && IsLeftArmJoint(j)) {
                d += 0.40f * heightScale;
            }

            // Prevent lower leg / feet from grabbing hands when arms hang low.
            if (p.y < hipY - 0.05f * heightScale && std::abs(p.x) < shoulderX * 0.95f && IsArmJoint(j)) {
                d += 0.30f * heightScale;
            }
        }

        if (d < bestDist) {
            bestDist = d;
            outNearestJoint = j;
        }

        float w = 0.0f;
        if (solverMode == 0) {
            // Voxel/geodesic style tight exponential falloff around separated bones.
            w = std::exp(-(d * d) * invTwoSigmaSq * 1.45f);
        } else if (solverMode == 1) {
            // Initial smooth seed before Laplacian diffusion over mesh adjacency.
            const float denom = d * d + eps * 1.25f;
            w = 1.0f / (denom * denom);
        } else {
            // Inverse-distance heat falloff.
            const float denom = d * d + eps;
            w = 1.0f / (denom * denom);
        }
        weights[static_cast<size_t>(j)] = std::isfinite(w) ? w : 0.0f;
    }

    NormalizeFullWeights(weights, outNearestJoint);
    return weights;
}

} // namespace

std::array<Vec3, J_Count> GenerateHumanoidLandmarks(float heightMeters) {
    const float h = (std::isfinite(heightMeters) && heightMeters > 0.2f) ? heightMeters : 1.78f;
    const float s = h / 1.78f;

    std::array<Vec3, J_Count> p{};
    // Centerline (exact X == 0.0f)
    p[J_Hips]    = {0.0f, 0.96f * s, 0.0f};
    p[J_Spine01] = {0.0f, 1.12f * s, 0.01f * s};
    p[J_Spine02] = {0.0f, 1.28f * s, 0.015f * s};
    p[J_Chest]   = {0.0f, 1.43f * s, 0.005f * s};
    p[J_Neck]    = {0.0f, 1.54f * s, 0.005f * s};
    p[J_Head]    = {0.0f, 1.69f * s, 0.015f * s};

    // Mirrored pairs (+X is Left, -X is Right matching PoseLibrary convention)
    auto setPair = [&](JointId leftId, JointId rightId, float xAbs, float y, float z) {
        p[leftId]  = { xAbs * s, y * s, z * s};
        p[rightId] = {-xAbs * s, y * s, z * s};
    };

    setPair(J_Clavicle_L, J_Clavicle_R, 0.09f, 1.44f, 0.01f);
    setPair(J_UpperArm_L, J_UpperArm_R, 0.20f, 1.43f, 0.00f);
    setPair(J_LowerArm_L, J_LowerArm_R, 0.36f, 1.21f, -0.01f);
    setPair(J_Hand_L,     J_Hand_R,     0.49f, 0.96f, 0.02f);
    setPair(J_Thigh_L,    J_Thigh_R,    0.105f, 0.92f, 0.00f);
    setPair(J_Calf_L,     J_Calf_R,     0.115f, 0.50f, 0.02f);
    setPair(J_Foot_L,     J_Foot_R,     0.125f, 0.07f, 0.00f);
    setPair(J_Toe_L,      J_Toe_R,      0.125f, 0.025f, 0.145f);
    return p;
}

SkinBinding ComputeAutoSkinWeights(
    const MeshData& mesh,
    const std::array<Vec3, J_Count>& joints,
    int solverMode) {

    SkinBinding binding;
    binding.restJointPositions.assign(joints.begin(), joints.end());

    const size_t vertCount = mesh.vertices.size();
    binding.influences.resize(vertCount);
    if (vertCount == 0) {
        return binding;
    }

    const float approxHeight = std::max(0.5f, joints[J_Head].y - std::min(joints[J_Toe_L].y, joints[J_Foot_L].y));
    const float heightScale = approxHeight / 1.66f;
    const auto segs = BuildBoneSegments(joints);

    std::vector<std::array<float, J_Count>> fullWeights(vertCount);
    std::vector<int> nearestJoints(vertCount, 0);

    for (size_t i = 0; i < vertCount; ++i) {
        fullWeights[i] = ComputeVertexInitialWeights(
            mesh.vertices[i].pos,
            segs,
            joints,
            heightScale,
            solverMode,
            nearestJoints[i]);
    }

    if (solverMode == 1 && !mesh.indices.empty()) {
        const auto adj = BuildVertexAdjacency(mesh);
        std::vector<std::array<float, J_Count>> nextWeights(vertCount);
        constexpr int kDiffusionIters = 8;
        for (int iter = 0; iter < kDiffusionIters; ++iter) {
            for (size_t i = 0; i < vertCount; ++i) {
                const auto& nbrs = adj[i];
                if (nbrs.empty()) {
                    nextWeights[i] = fullWeights[i];
                    continue;
                }
                std::array<float, J_Count> avg{};
                const float invN = 1.0f / static_cast<float>(nbrs.size());
                for (uint32_t nb : nbrs) {
                    const auto& nw = fullWeights[nb];
                    for (int j = 0; j < kJointCount; ++j) {
                        avg[static_cast<size_t>(j)] += nw[static_cast<size_t>(j)];
                    }
                }
                for (int j = 0; j < kJointCount; ++j) {
                    const size_t idx = static_cast<size_t>(j);
                    nextWeights[i][idx] = 0.55f * fullWeights[i][idx] + 0.45f * (avg[idx] * invN);
                }
                NormalizeFullWeights(nextWeights[i], nearestJoints[i]);
            }
            fullWeights.swap(nextWeights);
        }
    }

    for (size_t i = 0; i < vertCount; ++i) {
        binding.influences[i] = PackTop4Normalized(fullWeights[i], nearestJoints[i]);
    }
    return binding;
}

void ApplyWeightBrush(
    SkinBinding& binding,
    const MeshData& mesh,
    int jointIdx,
    const Vec3& hitPos,
    float radius,
    float strength,
    int toolMode) {

    const size_t vertCount = mesh.vertices.size();
    if (vertCount == 0 || binding.influences.size() != vertCount) {
        return;
    }

    const float clampedStrength = Clamp(strength, 0.0f, 1.0f);
    if (toolMode == 3) {
        // Normalize mode (all vertices if radius <= 0, otherwise affected sphere).
        for (size_t i = 0; i < vertCount; ++i) {
            if (radius > 0.0f && Length(mesh.vertices[i].pos - hitPos) > radius) {
                continue;
            }
            const auto unpacked = UnpackInfluence(binding.influences[i]);
            binding.influences[i] = PackTop4Normalized(unpacked, binding.influences[i].joints[0]);
        }
        return;
    }

    if (radius <= 1e-6f || clampedStrength <= 1e-6f) {
        return;
    }

    if (toolMode == 0) {
        // Paint
        if (jointIdx < 0 || jointIdx >= kJointCount) return;
        for (size_t i = 0; i < vertCount; ++i) {
            const float d = Length(mesh.vertices[i].pos - hitPos);
            if (d >= radius) continue;
            const float u = d / radius;
            const float falloff = (1.0f - u * u);
            auto w = UnpackInfluence(binding.influences[i]);
            w[static_cast<size_t>(jointIdx)] += falloff * clampedStrength;
            binding.influences[i] = PackTop4Normalized(w, jointIdx);
        }
    } else if (toolMode == 1) {
        // Smooth over mesh adjacency
        const auto adj = BuildVertexAdjacency(mesh);
        std::vector<SkinInfluence> updated = binding.influences;
        for (size_t i = 0; i < vertCount; ++i) {
            const float d = Length(mesh.vertices[i].pos - hitPos);
            if (d >= radius || adj[i].empty()) continue;
            const float u = d / radius;
            const float blend = (1.0f - u * u) * clampedStrength;

            const auto selfW = UnpackInfluence(binding.influences[i]);
            std::array<float, J_Count> avgW{};
            const float invN = 1.0f / static_cast<float>(adj[i].size());
            for (uint32_t nb : adj[i]) {
                const auto nw = UnpackInfluence(binding.influences[nb]);
                for (int j = 0; j < kJointCount; ++j) {
                    avgW[static_cast<size_t>(j)] += nw[static_cast<size_t>(j)];
                }
            }

            std::array<float, J_Count> outW{};
            for (int j = 0; j < kJointCount; ++j) {
                const size_t idx = static_cast<size_t>(j);
                outW[idx] = selfW[idx] * (1.0f - blend) + (avgW[idx] * invN) * blend;
            }
            updated[i] = PackTop4Normalized(outW, binding.influences[i].joints[0]);
        }
        binding.influences.swap(updated);
    } else if (toolMode == 2) {
        // Mirror L <-> R
        std::vector<SkinInfluence> updated = binding.influences;
        for (size_t i = 0; i < vertCount; ++i) {
            const Vec3 p = mesh.vertices[i].pos;
            const float d = Length(p - hitPos);
            if (d >= radius) continue;
            const float u = d / radius;
            const float blend = (1.0f - u * u) * clampedStrength;

            const Vec3 mirrorPos{-p.x, p.y, p.z};
            size_t bestSrc = i;
            float bestDistSq = std::numeric_limits<float>::max();
            for (size_t s = 0; s < vertCount; ++s) {
                const Vec3 diff = mesh.vertices[s].pos - mirrorPos;
                const float dSq = Dot(diff, diff);
                if (dSq < bestDistSq) {
                    bestDistSq = dSq;
                    bestSrc = s;
                }
            }

            const auto srcW = UnpackInfluence(binding.influences[bestSrc]);
            std::array<float, J_Count> mirroredW{};
            for (int j = 0; j < kJointCount; ++j) {
                const int mj = MirrorJointIndex(j);
                mirroredW[static_cast<size_t>(mj)] += srcW[static_cast<size_t>(j)];
            }

            const auto selfW = UnpackInfluence(binding.influences[i]);
            std::array<float, J_Count> outW{};
            for (int j = 0; j < kJointCount; ++j) {
                const size_t idx = static_cast<size_t>(j);
                outW[idx] = selfW[idx] * (1.0f - blend) + mirroredW[idx] * blend;
            }
            updated[i] = PackTop4Normalized(outW, MirrorJointIndex(binding.influences[bestSrc].joints[0]));
        }
        binding.influences.swap(updated);
    }
}

void UpdateWeightPreviewAttribute(
    MeshData& mesh,
    const SkinBinding& binding,
    int selectedJoint) {

    const size_t vertCount = mesh.vertices.size();
    if (binding.influences.size() != vertCount) {
        return;
    }

    for (size_t i = 0; i < vertCount; ++i) {
        float w = 0.0f;
        const SkinInfluence& inf = binding.influences[i];
        for (int k = 0; k < 4; ++k) {
            if (static_cast<int>(inf.joints[k]) == selectedJoint) {
                w += inf.weights[k];
            }
        }
        mesh.vertices[i].weight = Clamp(w, 0.0f, 1.0f);
    }
}

void EvaluateLinearBlendSkinning(
    const MeshData& restMesh,
    const SkinBinding& binding,
    const std::array<Vec3, J_Count>& curPos,
    const std::array<Quat, J_Count>& curDeltaRot,
    MeshData& outMesh) {

    const size_t vertCount = restMesh.vertices.size();
    if (&outMesh != &restMesh) {
        outMesh.vertices.resize(vertCount);
        outMesh.indices = restMesh.indices;
    }

    if (vertCount == 0 || binding.influences.size() != vertCount) {
        if (&outMesh != &restMesh) {
            outMesh.vertices = restMesh.vertices;
        }
        return;
    }

    std::array<Quat, J_Count> unitRots{};
    std::array<Vec3, J_Count> restPos{};
    const bool hasRestPos = (binding.restJointPositions.size() >= static_cast<size_t>(J_Count));
    for (int j = 0; j < kJointCount; ++j) {
        unitRots[static_cast<size_t>(j)] = curDeltaRot[static_cast<size_t>(j)].Normalized();
        restPos[static_cast<size_t>(j)] = hasRestPos ? binding.restJointPositions[static_cast<size_t>(j)] : curPos[static_cast<size_t>(j)];
    }

    for (size_t i = 0; i < vertCount; ++i) {
        const Vertex restV = restMesh.vertices[i];
        const SkinInfluence& inf = binding.influences[i];

        Vec3 skinnedPos{0.0f, 0.0f, 0.0f};
        Vec3 skinnedNrm{0.0f, 0.0f, 0.0f};
        float weightSum = 0.0f;

        for (int k = 0; k < 4; ++k) {
            const float w = inf.weights[k];
            if (w <= 0.0f) continue;
            const int j = static_cast<int>(inf.joints[k]);
            if (j < 0 || j >= kJointCount) continue;

            const size_t jIdx = static_cast<size_t>(j);
            const Vec3 p = curPos[jIdx] + unitRots[jIdx].RotateVec(restV.pos - restPos[jIdx]);
            const Vec3 n = unitRots[jIdx].RotateVec(restV.normal);

            skinnedPos += p * w;
            skinnedNrm += n * w;
            weightSum += w;
        }

        Vertex outV = restV;
        if (weightSum > 1e-6f && IsFiniteVec3(skinnedPos)) {
            const float inv = 1.0f / weightSum;
            outV.pos = skinnedPos * inv;
            const float nLen = Length(skinnedNrm);
            outV.normal = (nLen > 1e-6f && IsFiniteVec3(skinnedNrm)) ? (skinnedNrm / nLen) : restV.normal;
        }
        outMesh.vertices[i] = outV;
    }
}

void EvaluateDualQuatSkinning(
    const MeshData& restMesh,
    const SkinBinding& binding,
    const std::array<Vec3, J_Count>& curPos,
    const std::array<Quat, J_Count>& curDeltaRot,
    MeshData& outMesh) {

    const size_t vertCount = restMesh.vertices.size();
    if (&outMesh != &restMesh) {
        outMesh.vertices.resize(vertCount);
        outMesh.indices = restMesh.indices;
    }

    if (vertCount == 0 || binding.influences.size() != vertCount) {
        if (&outMesh != &restMesh) {
            outMesh.vertices = restMesh.vertices;
        }
        return;
    }

    std::array<DualQuat, J_Count> jointDQs{};
    const bool hasRestPos = (binding.restJointPositions.size() >= static_cast<size_t>(J_Count));
    for (int j = 0; j < kJointCount; ++j) {
        const size_t jIdx = static_cast<size_t>(j);
        const Quat r = curDeltaRot[jIdx].Normalized();
        const Vec3 restJ = hasRestPos ? binding.restJointPositions[jIdx] : curPos[jIdx];
        const Vec3 t = curPos[jIdx] - r.RotateVec(restJ);
        jointDQs[jIdx] = DualQuat::FromRotTrans(r, t);
    }

    for (size_t i = 0; i < vertCount; ++i) {
        const Vertex restV = restMesh.vertices[i];
        const SkinInfluence& inf = binding.influences[i];

        DualQuat dqs[4];
        float ws[4] = {0.0f, 0.0f, 0.0f, 0.0f};
        int count = 0;
        for (int k = 0; k < 4; ++k) {
            const float w = inf.weights[k];
            const int j = static_cast<int>(inf.joints[k]);
            if (w <= 0.0f || j < 0 || j >= kJointCount) continue;
            dqs[count] = jointDQs[static_cast<size_t>(j)];
            ws[count] = w;
            ++count;
        }

        Vertex outV = restV;
        if (count > 0) {
            const DualQuat blended = DualQuat::Blend(dqs, ws, count);
            const Vec3 pos = blended.TransformPoint(restV.pos);
            const Vec3 nrm = blended.real.RotateVec(restV.normal);
            if (IsFiniteVec3(pos)) {
                outV.pos = pos;
            }
            const float nLen = Length(nrm);
            if (nLen > 1e-6f && IsFiniteVec3(nrm)) {
                outV.normal = nrm / nLen;
            }
        }
        outMesh.vertices[i] = outV;
    }
}

} // namespace cs
