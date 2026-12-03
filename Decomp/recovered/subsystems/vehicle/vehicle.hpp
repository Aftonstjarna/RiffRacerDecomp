#pragma once
// Integrated Tier-3 behavioral recovery for Riff Racer vehicle rigid-body and wheel helpers.
// Offset, RVA, and arithmetic evidence recorded from Game.exe (SHA-256 2d1af8a0...a58e2),
// ReRiff/NativeLinux/reference/vehicle-{body,angular,force}-access.asm, and
// gaVehiclePhys.phys_applySuspAndTyreForces_HI / elMatrix.{setToYRotMatrix,operator*=}.
// Tier-3 classification: high_level_unmatched (0 compiler-built matching-byte credit).
#include "../common/types.hpp"
#include <array>
#include <cstdint>

namespace rr::recovered::vehicle {

// Verified elPhysBody / btRigidBody layout offsets (Game.exe SHA-256 2d1af8a0...a58e2).
inline constexpr std::uint32_t kBodyPointerOffset = 0x78u;
inline constexpr std::uint32_t kCollisionFlagsOffset = 0xCCu;
inline constexpr std::uint32_t kActivationStateOffset = 0xD8u;
inline constexpr std::uint32_t kDeactivationTimerOffset = 0xDCu;
inline constexpr std::uint32_t kInverseInertiaWorldOffset = 0x100u; // 3 rows at +0x100, +0x110, +0x120
inline constexpr std::uint32_t kLinearVelocityOffset = 0x130u;
inline constexpr std::uint32_t kAngularVelocityOffset = 0x140u;
inline constexpr std::uint32_t kInverseMassOffset = 0x150u;
inline constexpr std::uint32_t kLinearFactorOffset = 0x154u;
inline constexpr std::uint32_t kTotalForceOffset = 0x194u;
inline constexpr std::uint32_t kTotalTorqueOffset = 0x1A4u;
inline constexpr std::uint32_t kAngularFactorOffset = 0x218u;

// Verified elPhysBody vtable and accessor/force RVAs (image base 0x400000).
inline constexpr std::uint32_t kBodyVtableRva = 0x5F982Cu;
inline constexpr std::uint32_t kGetVelRva = 0x3B0B0u;
inline constexpr std::uint32_t kSetVelRva = 0x3B0E0u;
inline constexpr std::uint32_t kGetAngVelRva = 0x3B160u;
inline constexpr std::uint32_t kSetAngVelRva = 0x3B190u;
inline constexpr std::uint32_t kApplyForceRva = 0x3B660u;                 // vtable slot +32
inline constexpr std::uint32_t kConvertTorqueToAngAccelRva = 0x3B8B0u;
inline constexpr std::uint32_t kConvertLinearImpulseToAccelRva = 0x3B990u;
inline constexpr std::uint32_t kGetTotalTorqueRva = 0x3B9F0u;
inline constexpr std::uint32_t kGetTotalForceRva = 0x3BA20u;
inline constexpr std::uint32_t kApplyTorqueRva = 0x3BB50u;                // vtable slot +36
inline constexpr std::uint32_t kSteerYRotRva = 0x58420u;                  // elMatrix::setToYRotMatrix
inline constexpr std::uint32_t kMatrixMulAssignRva = 0x59300u;            // elMatrix::operator*=

// Collision/body flags at +0xCC tested via `test BYTE PTR [eax+0xcc], 0x3`.
inline constexpr std::uint32_t kCollisionFlagStatic = 0x1u;
inline constexpr std::uint32_t kCollisionFlagKinematic = 0x2u;
inline constexpr std::uint32_t kStaticOrKinematicFlags = 0x3u;

// Bullet activation states at +0xD8 verified in setVel/setAngVel/applyForce.
inline constexpr int kActivationActive = 1;
inline constexpr int kActivationIslandSleeping = 2;
inline constexpr int kActivationWantsDeactivation = 3;
inline constexpr int kActivationDisableDeactivation = 4;
inline constexpr int kActivationDisableSimulation = 5;

struct RigidBodyView {
    Vec3 linear_velocity;
    Vec3 angular_velocity;
    int activation_state = 0;
    float deactivation_timer = 0.0f;
};

struct RigidBodyState {
    std::array<Vec3, 3> inverse_inertia_world{}; // +0x100, +0x110, +0x120 (world-space rows)
    Vec3 linear_velocity{};                      // +0x130
    Vec3 angular_velocity{};                     // +0x140
    float inverse_mass = 0.0f;                   // +0x150
    Vec3 linear_factor{1.0f, 1.0f, 1.0f};        // +0x154
    Vec3 total_force{};                          // +0x194
    Vec3 total_torque{};                         // +0x1A4
    Vec3 angular_factor{1.0f, 1.0f, 1.0f};       // +0x218
    std::uint32_t collision_flags = 0u;          // +0xCC (static=0x1, kinematic=0x2)
    int activation_state = kActivationActive;    // +0xD8
    float deactivation_timer = 0.0f;             // +0xDC
};

struct WheelContact {
    Vec3 contact_point;
    Vec3 contact_normal{0.0f, 1.0f, 0.0f};
    float suspension_length = 0.0f;
    bool in_contact = false;
    int surface_type = 0;
};

struct WheelFrame {
    Vec3 right{1.0f, 0.0f, 0.0f};
    Vec3 up{0.0f, 1.0f, 0.0f};
    Vec3 forward{0.0f, 0.0f, 1.0f};
};

// Projects a RigidBodyState into the lightweight RigidBodyView snapshot.
RigidBodyView to_view(const RigidBodyState& body);

// Shared native wake sequence (`test [eax+0xcc], 3`; states 4/5 keep state but clear +0xDC).
void wake_body(RigidBodyState& body);

// elPhysBody::getVel (RVA 0x3B0B0) / elPhysBody::setVel (RVA 0x3B0E0).
Vec3 get_linear_velocity(const RigidBodyState& body);
void set_linear_velocity(RigidBodyState& body, const Vec3& velocity);

// elPhysBody::getAngVel (RVA 0x3B160) / elPhysBody::setAngVel (RVA 0x3B190).
// Wakes eligible sleeping bodies even when the angular velocity value is unchanged.
Vec3 get_angular_velocity(const RigidBodyState& body);
void set_angular_velocity(RigidBodyState& body, const Vec3& angular_velocity);

// elPhysBody::getTotalForce (RVA 0x3BA20) / elPhysBody::getTotalTorque (RVA 0x3B9F0).
Vec3 get_total_force(const RigidBodyState& body);
Vec3 get_total_torque(const RigidBodyState& body);

// elPhysBody::applyForce (vtable +32, RVA 0x3B660).
// Wakes eligible bodies even for zero force, scales force by linear_factor (+0x154),
// and accumulates rel_pos x scaled_force scaled by angular_factor (+0x218).
void apply_force_at_position(RigidBodyState& body, const Vec3& force, const Vec3& rel_pos);

// elPhysBody::applyTorque (vtable +36, RVA 0x3BB50).
// Scales torque by angular_factor (+0x218) and accumulates into total_torque WITHOUT waking.
void apply_torque(RigidBodyState& body, const Vec3& torque);

// elPhysBody::convertLinearImpulseToAccel (RVA 0x3B990).
Vec3 convert_linear_impulse_to_accel(const RigidBodyState& body, const Vec3& impulse);

// elPhysBody::convertTorqueImpulseToAngAccel (RVA 0x3B8B0).
Vec3 convert_torque_impulse_to_ang_accel(const RigidBodyState& body, const Vec3& torque_impulse);

// Steered wheel local-to-world frame helper matching elMatrix::setToYRotMatrix(steer_angle)
// multiplied by the body orientation matrix (gaVehiclePhys::phys_applySuspAndTyreForces_HI).
WheelFrame compute_steered_wheel_frame(const WheelFrame& body_frame, float steer_angle);
WheelFrame compute_steered_wheel_frame(const Matrix3x4& body_transform, float steer_angle);

// Applies a wheel contact force at (contact.contact_point - body_position) when contact.in_contact
// is true. Returns true if applied (and body wake attempted), false if not in contact.
bool apply_wheel_contact_force(RigidBodyState& body,
                               const WheelContact& contact,
                               const Vec3& force,
                               const Vec3& body_position = Vec3{});

} // namespace rr::recovered::vehicle
