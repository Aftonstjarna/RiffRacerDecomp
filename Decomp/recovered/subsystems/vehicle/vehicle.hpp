#pragma once
// Scaffold for integrated Tier-3 vehicle physics recovery.
// Offset and RVA evidence recorded from Game.exe (SHA-256 2d1af8a0...a58e2)
// and ReRiff/NativeLinux/PHYSICS-RECOVERY.md.
#include "../common/types.hpp"
#include <cstdint>

namespace rr::recovered::vehicle {

// Verified elPhysBody / btRigidBody layout offsets and accessor RVAs.
inline constexpr std::uint32_t kBodyPointerOffset = 0x78u;
inline constexpr std::uint32_t kActivationStateOffset = 0xD8u;
inline constexpr std::uint32_t kDeactivationTimerOffset = 0xDCu;
inline constexpr std::uint32_t kLinearVelocityOffset = 0x130u;
inline constexpr std::uint32_t kAngularVelocityOffset = 0x140u;

inline constexpr std::uint32_t kGetVelRva = 0x3B0B0u;
inline constexpr std::uint32_t kSetVelRva = 0x3B0E0u;
inline constexpr std::uint32_t kGetAngVelRva = 0x3B160u;
inline constexpr std::uint32_t kSetAngVelRva = 0x3B190u;

struct RigidBodyView {
    Vec3 linear_velocity;
    Vec3 angular_velocity;
    int activation_state = 0;
    float deactivation_timer = 0.0f;
};

struct WheelContact {
    Vec3 contact_point;
    Vec3 contact_normal{0.0f, 1.0f, 0.0f};
    float suspension_length = 0.0f;
    bool in_contact = false;
    int surface_type = 0;
};

} // namespace rr::recovered::vehicle
