#pragma once

#include "../core/Math.h"

namespace cs {

struct SurfaceHit {
    float height = 0.0f;
    Vec3 normal{0.0f, 1.0f, 0.0f};
    bool isStair = false;
};

// Lightweight procedural test course with:
//   - Flat ground plane at y = 0
//   - Walkable ramp / slope (x in [1.5, 4.5], z in [1.0, 6.0])
//   - Staircase (x in [-4.5, -1.5], z in [1.0, 4.2], 8 steps x 0.18m rise)
//   - Optional steep wall/slope (x in [5.5, 8.5], z in [1.0, 4.0], ~60 deg)
struct TestCourseGeometry {
    float groundY = 0.0f;

    float rampMinX = 1.5f;
    float rampMaxX = 4.5f;
    float rampMinZ = 1.0f;
    float rampMaxZ = 6.0f;
    float rampTopY = 1.4f;

    float stairMinX = -4.5f;
    float stairMaxX = -1.5f;
    float stairMinZ = 1.0f;
    int stairCount = 8;
    float stairStepRise = 0.18f;
    float stairStepRun = 0.40f;

    float steepMinX = 5.5f;
    float steepMaxX = 8.5f;
    float steepMinZ = 1.0f;
    float steepMaxZ = 4.0f;
    float steepTopY = 5.0f;

    SurfaceHit QuerySurface(float x, float z) const;
};

struct CapsuleBounds {
    Vec3 bottomCenter{0.0f, 0.0f, 0.0f};
    Vec3 topCenter{0.0f, 1.76f, 0.0f};
    Vec3 center{0.0f, 0.88f, 0.0f};
    float radius = 0.32f;
    float halfHeight = 0.56f; // cylindrical segment half-height (total height = 2*halfHeight + 2*radius)
};

struct CharacterPhysicsConfig {
    float radius = 0.32f;
    float halfHeight = 0.56f;
    float stepOffset = 0.25f;
    float slopeLimitDeg = 45.0f;
    float gravity = -20.0f;
    float jumpSpeed = 6.5f;
    float maxSpeed = 5.5f;
    float acceleration = 28.0f;
    float deceleration = 22.0f;
    float airControl = 0.35f;
    float groundSnapDist = 0.08f;
};

class CharacterController {
public:
    CharacterController() = default;
    explicit CharacterController(const CharacterPhysicsConfig& config);

    void Reset(const Vec3& feetPosition = {0.0f, 0.0f, 0.0f}, float yawRad = 0.0f);

    // Advances the character capsule by dt seconds.
    // moveInputWorld is planar desired direction/magnitude (x, 0, z).
    // If course is nullptr, a default TestCourseGeometry is used.
    void Step(
        float dt,
        const Vec3& moveInputWorld,
        bool jumpPressed,
        const TestCourseGeometry* course = nullptr);

    const Vec3& Position() const { return m_position; }
    const Vec3& Velocity() const { return m_velocity; }
    const Vec3& GroundNormal() const { return m_groundNormal; }
    float FacingYaw() const { return m_facingYaw; }
    bool IsGrounded() const { return m_grounded; }
    const CharacterPhysicsConfig& Config() const { return m_config; }
    CharacterPhysicsConfig& Config() { return m_config; }

    CapsuleBounds GetCapsuleBounds() const;

private:
    CharacterPhysicsConfig m_config{};
    Vec3 m_position{0.0f, 0.0f, 0.0f}; // Feet center position
    Vec3 m_velocity{0.0f, 0.0f, 0.0f};
    Vec3 m_groundNormal{0.0f, 1.0f, 0.0f};
    float m_facingYaw = 0.0f;
    bool m_grounded = false;
};

} // namespace cs
