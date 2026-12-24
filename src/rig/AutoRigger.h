#pragma once

#include "../core/Math.h"
#include "../core/Types.h"
#include "Skeleton.h"

#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace cs {

struct Quat {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float w = 1.0f;

    static Quat Identity() {
        return {0.0f, 0.0f, 0.0f, 1.0f};
    }

    static float Dot(const Quat& a, const Quat& b) {
        return a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w;
    }

    static Quat FromAxisAngle(const Vec3& axis, float angleRad) {
        const Vec3 n = cs::Normalize(axis);
        const float half = angleRad * 0.5f;
        const float s = std::sin(half);
        return Quat{n.x * s, n.y * s, n.z * s, std::cos(half)}.Normalized();
    }

    static Quat FromTwoVectors(const Vec3& from, const Vec3& to) {
        const Vec3 f = cs::Normalize(from);
        const Vec3 t = cs::Normalize(to);
        const float d = cs::Clamp(cs::Dot(f, t), -1.0f, 1.0f);

        if (d > 0.9999f) {
            return Identity();
        }
        if (d < -0.9999f) {
            Vec3 ortho = cs::Cross({1.0f, 0.0f, 0.0f}, f);
            if (cs::Length(ortho) < 1e-4f) {
                ortho = cs::Cross({0.0f, 0.0f, 1.0f}, f);
            }
            return FromAxisAngle(ortho, 3.14159265358979323846f);
        }

        const Vec3 c = cs::Cross(f, t);
        const float s = std::sqrt((1.0f + d) * 2.0f);
        const float invS = 1.0f / s;
        return Quat{c.x * invS, c.y * invS, c.z * invS, s * 0.5f}.Normalized();
    }

    Quat Normalized() const {
        const float lenSq = x * x + y * y + z * z + w * w;
        if (lenSq < 1e-12f) {
            return Identity();
        }
        const float inv = 1.0f / std::sqrt(lenSq);
        return {x * inv, y * inv, z * inv, w * inv};
    }

    void Normalize() {
        *this = Normalized();
    }

    Quat Conjugate() const {
        return {-x, -y, -z, w};
    }

    Quat operator+(const Quat& r) const {
        return {x + r.x, y + r.y, z + r.z, w + r.w};
    }

    Quat operator*(float s) const {
        return {x * s, y * s, z * s, w * s};
    }

    Quat operator*(const Quat& r) const {
        return {
            w * r.x + x * r.w + y * r.z - z * r.y,
            w * r.y - x * r.z + y * r.w + z * r.x,
            w * r.z + x * r.y - y * r.x + z * r.w,
            w * r.w - x * r.x - y * r.y - z * r.z
        };
    }

    Vec3 RotateVec(const Vec3& v) const {
        const Vec3 qv{x, y, z};
        const Vec3 t = cs::Cross(qv, v) * 2.0f;
        return v + t * w + cs::Cross(qv, t);
    }

    Mat4 ToMat4() const {
        const Quat q = Normalized();
        const float xx = q.x * q.x;
        const float yy = q.y * q.y;
        const float zz = q.z * q.z;
        const float xy = q.x * q.y;
        const float xz = q.x * q.z;
        const float yz = q.y * q.z;
        const float wx = q.w * q.x;
        const float wy = q.w * q.y;
        const float wz = q.w * q.z;

        Mat4 m{};
        m.m[0][0] = 1.0f - 2.0f * (yy + zz);
        m.m[0][1] = 2.0f * (xy - wz);
        m.m[0][2] = 2.0f * (xz + wy);
        m.m[0][3] = 0.0f;

        m.m[1][0] = 2.0f * (xy + wz);
        m.m[1][1] = 1.0f - 2.0f * (xx + zz);
        m.m[1][2] = 2.0f * (yz - wx);
        m.m[1][3] = 0.0f;

        m.m[2][0] = 2.0f * (xz - wy);
        m.m[2][1] = 2.0f * (yz + wx);
        m.m[2][2] = 1.0f - 2.0f * (xx + yy);
        m.m[2][3] = 0.0f;

        m.m[3][0] = 0.0f;
        m.m[3][1] = 0.0f;
        m.m[3][2] = 0.0f;
        m.m[3][3] = 1.0f;
        return m;
    }

    static Quat Slerp(const Quat& a, const Quat& b, float t) {
        Quat qa = a.Normalized();
        Quat qb = b.Normalized();
        float d = Dot(qa, qb);
        if (d < 0.0f) {
            qb = {-qb.x, -qb.y, -qb.z, -qb.w};
            d = -d;
        }
        t = cs::Clamp(t, 0.0f, 1.0f);
        if (d > 0.9995f) {
            return Quat{
                qa.x + (qb.x - qa.x) * t,
                qa.y + (qb.y - qa.y) * t,
                qa.z + (qb.z - qa.z) * t,
                qa.w + (qb.w - qa.w) * t
            }.Normalized();
        }
        const float theta0 = std::acos(cs::Clamp(d, -1.0f, 1.0f));
        const float theta = theta0 * t;
        const float sinTheta0 = std::sin(theta0);
        const float s0 = std::cos(theta) - d * std::sin(theta) / sinTheta0;
        const float s1 = std::sin(theta) / sinTheta0;
        return Quat{
            qa.x * s0 + qb.x * s1,
            qa.y * s0 + qb.y * s1,
            qa.z * s0 + qb.z * s1,
            qa.w * s0 + qb.w * s1
        }.Normalized();
    }
};

struct DualQuat {
    Quat real{0.0f, 0.0f, 0.0f, 1.0f};
    Quat dual{0.0f, 0.0f, 0.0f, 0.0f};

    static DualQuat Identity() {
        return {};
    }

    static DualQuat FromRotTrans(const Quat& rot, const Vec3& trans) {
        const Quat r = rot.Normalized();
        const Quat t{trans.x, trans.y, trans.z, 0.0f};
        const Quat d = (t * r) * 0.5f;
        return {r, d};
    }

    DualQuat Normalized() const {
        const float lenSq = real.x * real.x + real.y * real.y + real.z * real.z + real.w * real.w;
        if (lenSq < 1e-12f) {
            return Identity();
        }
        const float inv = 1.0f / std::sqrt(lenSq);
        return {
            {real.x * inv, real.y * inv, real.z * inv, real.w * inv},
            {dual.x * inv, dual.y * inv, dual.z * inv, dual.w * inv}
        };
    }

    void Normalize() {
        *this = Normalized();
    }

    Vec3 GetTranslation() const {
        const Quat t = (dual * 2.0f) * real.Conjugate();
        return {t.x, t.y, t.z};
    }

    Vec3 TransformPoint(const Vec3& p) const {
        const DualQuat n = Normalized();
        return n.real.RotateVec(p) + n.GetTranslation();
    }

    static DualQuat Blend(const DualQuat& a, const DualQuat& b, float t) {
        const float w = cs::Clamp(t, 0.0f, 1.0f);
        const float sign = (Quat::Dot(a.real, b.real) < 0.0f) ? -1.0f : 1.0f;
        const float s0 = 1.0f - w;
        const float s1 = w * sign;
        return DualQuat{
            a.real * s0 + b.real * s1,
            a.dual * s0 + b.dual * s1
        }.Normalized();
    }

    static DualQuat Blend(const DualQuat* dqs, const float* weights, int count) {
        if (!dqs || !weights || count <= 0) {
            return Identity();
        }
        DualQuat acc{{0.0f, 0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f, 0.0f}};
        int refIdx = -1;
        for (int i = 0; i < count; ++i) {
            if (weights[i] <= 0.0f) continue;
            if (refIdx < 0) refIdx = i;
            const float sign = (Quat::Dot(dqs[refIdx].real, dqs[i].real) < 0.0f) ? -1.0f : 1.0f;
            const float w = weights[i] * sign;
            acc.real = acc.real + dqs[i].real * w;
            acc.dual = acc.dual + dqs[i].dual * w;
        }
        if (refIdx < 0) {
            return Identity();
        }
        return acc.Normalized();
    }
};

struct SkinInfluence {
    uint16_t joints[4] = {0, 0, 0, 0};
    float weights[4] = {1.0f, 0.0f, 0.0f, 0.0f};
};

struct SkinBinding {
    std::vector<SkinInfluence> influences;
    std::vector<Vec3> restJointPositions;
};

std::array<Vec3, J_Count> GenerateHumanoidLandmarks(float heightMeters = 1.78f);

SkinBinding ComputeAutoSkinWeights(
    const MeshData& mesh,
    const std::array<Vec3, J_Count>& joints,
    int solverMode);

void ApplyWeightBrush(
    SkinBinding& binding,
    const MeshData& mesh,
    int jointIdx,
    const Vec3& hitPos,
    float radius,
    float strength,
    int toolMode);

void UpdateWeightPreviewAttribute(
    MeshData& mesh,
    const SkinBinding& binding,
    int selectedJoint);

void EvaluateLinearBlendSkinning(
    const MeshData& restMesh,
    const SkinBinding& binding,
    const std::array<Vec3, J_Count>& curPos,
    const std::array<Quat, J_Count>& curDeltaRot,
    MeshData& outMesh);

void EvaluateDualQuatSkinning(
    const MeshData& restMesh,
    const SkinBinding& binding,
    const std::array<Vec3, J_Count>& curPos,
    const std::array<Quat, J_Count>& curDeltaRot,
    MeshData& outMesh);

} // namespace cs
