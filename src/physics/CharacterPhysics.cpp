#include "CharacterPhysics.h"

#include <algorithm>
#include <cmath>

namespace cs {

namespace {

constexpr float kDegToRad = 0.01745329251994329577f;

Vec3 ApproachPlanar(const Vec3& current, const Vec3& target, float maxDelta) {
    const Vec3 delta{target.x - current.x, 0.0f, target.z - current.z};
    const float dist = std::hypot(delta.x, delta.z);
    if (dist <= maxDelta || dist < 1e-6f) {
        return {target.x, current.y, target.z};
    }
    const float scale = maxDelta / dist;
    return {current.x + delta.x * scale, current.y, current.z + delta.z * scale};
}

} // namespace

SurfaceHit TestCourseGeometry::QuerySurface(float x, float z) const {
    SurfaceHit best{};
    best.height = groundY;
    best.normal = {0.0f, 1.0f, 0.0f};
    best.isStair = false;

    // 1. Walkable ramp rising along +Z.
    if (x >= rampMinX && x <= rampMaxX && z >= rampMinZ && z <= rampMaxZ) {
        const float run = std::max(1e-4f, rampMaxZ - rampMinZ);
        const float t = Clamp((z - rampMinZ) / run, 0.0f, 1.0f);
        const float h = groundY + t * rampTopY;
        if (h >= best.height) {
            best.height = h;
            best.normal = Normalize({0.0f, run, -rampTopY});
            best.isStair = false;
        }
    }

    // 2. Staircase ascending along +Z.
    const float stairMaxZ = stairMinZ + static_cast<float>(stairCount) * stairStepRun;
    if (x >= stairMinX && x <= stairMaxX && z >= stairMinZ && z <= stairMaxZ && stairCount > 0) {
        const float localZ = z - stairMinZ;
        const int rawIdx = static_cast<int>(std::floor(localZ / std::max(1e-4f, stairStepRun)));
        const int stepIdx = std::clamp(rawIdx, 0, stairCount - 1);
        const float h = groundY + static_cast<float>(stepIdx + 1) * stairStepRise;
        if (h >= best.height) {
            best.height = h;
            best.normal = {0.0f, 1.0f, 0.0f};
            best.isStair = true;
        }
    }

    // 3. Steep unwalkable ramp (> slopeLimitDeg) for slope-limit testing.
    if (x >= steepMinX && x <= steepMaxX && z >= steepMinZ && z <= steepMaxZ) {
        const float run = std::max(1e-4f, steepMaxZ - steepMinZ);
        const float t = Clamp((z - steepMinZ) / run, 0.0f, 1.0f);
        const float h = groundY + t * steepTopY;
        if (h >= best.height) {
            best.height = h;
            best.normal = Normalize({0.0f, run, -steepTopY});
            best.isStair = false;
        }
    }

    return best;
}

CharacterController::CharacterController(const CharacterPhysicsConfig& config)
    : m_config(config) {}

void CharacterController::Reset(const Vec3& feetPosition, float yawRad) {
    m_position = feetPosition;
    m_velocity = {};
    m_groundNormal = {0.0f, 1.0f, 0.0f};
    m_facingYaw = yawRad;
    m_grounded = false;
}

void CharacterController::Step(
    float dt,
    const Vec3& moveInputWorld,
    bool jumpPressed,
    const TestCourseGeometry* course) {
    const float safeDt = Clamp(dt, 0.0f, 0.1f);
    if (safeDt <= 0.0f) {
        return;
    }

    static const TestCourseGeometry kDefaultCourse{};
    const TestCourseGeometry& geo = (course != nullptr) ? *course : kDefaultCourse;
    const float minWalkableNormalY = std::cos(Clamp(m_config.slopeLimitDeg, 1.0f, 89.0f) * kDegToRad);

    // 1. Planar input clamping & smooth acceleration / deceleration.
    Vec3 wish{moveInputWorld.x, 0.0f, moveInputWorld.z};
    const float wishMag = std::hypot(wish.x, wish.z);
    if (wishMag > 1.0f) {
        wish.x /= wishMag;
        wish.z /= wishMag;
    }

    const Vec3 targetVel{wish.x * m_config.maxSpeed, 0.0f, wish.z * m_config.maxSpeed};
    const float rate = (wishMag > 0.01f)
        ? (m_grounded ? m_config.acceleration : m_config.acceleration * m_config.airControl)
        : (m_grounded ? m_config.deceleration : m_config.deceleration * 0.25f);
    m_velocity = ApproachPlanar(m_velocity, targetVel, rate * safeDt);

    if (wishMag > 0.05f) {
        m_facingYaw = std::atan2(wish.x, wish.z);
    }

    // 2. Jump trigger when grounded.
    if (jumpPressed && m_grounded) {
        m_velocity.y = m_config.jumpSpeed;
        m_grounded = false;
    }

    // 3. Apply gravity.
    m_velocity.y += m_config.gravity * safeDt;

    // 4. Integrate candidate horizontal position and resolve slope limit & step-up.
    const float prevY = m_position.y;
    const SurfaceHit prevHit = geo.QuerySurface(m_position.x, m_position.z);

    float nextX = m_position.x + m_velocity.x * safeDt;
    float nextZ = m_position.z + m_velocity.z * safeDt;
    const SurfaceHit nextHit = geo.QuerySurface(nextX, nextZ);

    const float heightRise = nextHit.height - prevY;
    const bool walkableNext = (nextHit.normal.y >= minWalkableNormalY);

    if (heightRise > 0.0f) {
        // Block climbing surfaces steeper than slope limit or higher than stepOffset.
        if (!walkableNext || (heightRise > m_config.stepOffset && prevHit.height + m_config.stepOffset < nextHit.height)) {
            const SurfaceHit hitX = geo.QuerySurface(nextX, m_position.z);
            const SurfaceHit hitZ = geo.QuerySurface(m_position.x, nextZ);
            const bool blockX = (hitX.height - prevY > 0.0f) &&
                (hitX.normal.y < minWalkableNormalY || hitX.height - prevY > m_config.stepOffset);
            const bool blockZ = (hitZ.height - prevY > 0.0f) &&
                (hitZ.normal.y < minWalkableNormalY || hitZ.height - prevY > m_config.stepOffset);

            if (blockX) {
                nextX = m_position.x;
                m_velocity.x = 0.0f;
            }
            if (blockZ) {
                nextZ = m_position.z;
                m_velocity.z = 0.0f;
            }
        }
    }

    m_position.x = nextX;
    m_position.z = nextZ;

    // 5. Integrate vertical motion and ground/stair/slope resolution.
    const SurfaceHit ground = geo.QuerySurface(m_position.x, m_position.z);
    const bool groundWalkable = (ground.normal.y >= minWalkableNormalY);
    float nextY = m_position.y + m_velocity.y * safeDt;

    const float riseFromFeet = ground.height - m_position.y;
    const bool canStepUp = m_grounded && groundWalkable && riseFromFeet > 0.0f && riseFromFeet <= m_config.stepOffset;

    if (canStepUp) {
        // Smoothly step up onto stair tread or ramp lip.
        m_position.y = ground.height;
        m_velocity.y = 0.0f;
        m_groundNormal = ground.normal;
        m_grounded = true;
    } else if (nextY <= ground.height) {
        m_position.y = ground.height;
        if (m_velocity.y < 0.0f) {
            m_velocity.y = 0.0f;
        }
        m_groundNormal = ground.normal;
        m_grounded = groundWalkable;
    } else if (m_grounded && groundWalkable && (nextY - ground.height) <= m_config.groundSnapDist && m_velocity.y <= 0.0f) {
        // Stick smoothly when descending ramps.
        m_position.y = ground.height;
        m_velocity.y = 0.0f;
        m_groundNormal = ground.normal;
        m_grounded = true;
    } else {
        m_position.y = nextY;
        m_grounded = false;
        m_groundNormal = {0.0f, 1.0f, 0.0f};
    }
}

CapsuleBounds CharacterController::GetCapsuleBounds() const {
    CapsuleBounds b{};
    b.radius = m_config.radius;
    b.halfHeight = m_config.halfHeight;
    b.bottomCenter = m_position;
    const float totalHeight = 2.0f * (m_config.halfHeight + m_config.radius);
    b.topCenter = {m_position.x, m_position.y + totalHeight, m_position.z};
    b.center = {m_position.x, m_position.y + totalHeight * 0.5f, m_position.z};
    return b;
}

} // namespace cs
