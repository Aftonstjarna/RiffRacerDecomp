#pragma once
// Integrated Tier-3 behavioral recovery for Riff Racer vehicle rigid-body, suspension,
// tire force, and handling calculations.
// Offset, RVA, and arithmetic evidence recorded from Game.exe (SHA-256 2d1af8a0...a58e2),
// ReRiff/NativeLinux/reference/vehicle-{body,angular,force}-access.asm,
// ReRiff/NativeLinux/reference/vehicle-behavior-methods.json,
// ReRiff/NativeLinux/vehicle_{suspension,tires,behavior}.hpp,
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

// Track node flags tested by gaVehiclePhys::shouldStickToTrack.
inline constexpr std::uint32_t kNodeFlagForceStick = 0x8000u;
inline constexpr std::uint32_t kNodeFlagReleaseStick = 0x20000u;

// Surface type dispatch values in gaVehiclePhys::phys_calcLatFriction.
inline constexpr int kSurfaceTarmac = 0;
inline constexpr int kSurfaceDirt = 1;
inline constexpr int kSurfaceIce = 6;
inline constexpr int kSurfaceWet = 7;
inline constexpr int kSurfaceSand = 9;
inline constexpr int kSurfaceGrass = 13;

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

// gaSpring (tick / getMatchingFriction).
struct Spring {
    float stiffness = 0.0f;
    float friction = 0.0f;
    float velocity = 0.0f;
    float position = 0.0f;

    float tick(float target, float dt);
};

// gaSpring::getMatchingFriction (RVA 0x2FD99C, MethodDef 0x06001280):
// 30-row friction table with linear extrapolation at both ends.
float matching_friction(float stiffness);

// Steering parameters from gaVehicleParams / gaVehiclePhys::phys_calcSteerAngle.
struct SteeringParams {
    float steer20 = 30.0f;
    float steer100 = 6.0f;
    float drift_extra = 0.0f;
};

// Surface and handling friction coefficients from gaVehicleParams.
struct FrictionParams {
    float grip = 0.0f;
    float slip_cone = 0.0f;
    float dirt = 0.0f;
    float sand = 0.0f;
    float grass = 0.0f;
    float tarmac = 0.0f;
    float ice = 0.0f;
    float wet = 0.0f;
    float drift2 = 0.0f;
    float drift3 = 0.0f;
    float braking = 0.0f;
    float lift_off = 0.0f;
    float drift_slow = 0.0f;
    float brake_slow = 0.0f;
    float sand_slow = 0.0f;
};

// Suspension parameters and runtime state for phys_applySuspAndTyreForces_HI.
struct SuspensionInput {
    float dt = 0.0f;
    float mass = 0.0f;
    float stiffness = 0.0f;
    float damping = 0.0f;
    float smoothing = 0.0f;
    float compression = 0.0f;
    float wheel_extent = 0.0f;
    bool stick = false;
    Vec3 body_up{0.0f, 1.0f, 0.0f};
    Vec3 road_up{0.0f, 1.0f, 0.0f};
    Vec3 contact_normal{0.0f, 1.0f, 0.0f};
    Vec3 world_point{};
    Vec3 velocity{};
    Vec3 angular_velocity{};
};

struct SuspensionResult {
    float travel = 0.0f;
    float positive_load = 0.0f;
    float smoothed_load = 0.0f;
    Vec3 normal{0.0f, 1.0f, 0.0f};
    Vec3 point_velocity{};
    Vec3 force{};
};

struct WheelDriveWeights {
    std::array<float, 4> weights{};
    float denominator = 0.5f;
};

struct TireInput {
    float base_lateral_friction = 0.0f;
    float slip_cone = 0.0f;
    float throttle = 0.0f;
    float equalisation = 0.0f;
    float grip_reduction = 0.0f;
    int contacts = 0;
    float override_load = 0.0f;
    float traction_timer = 0.0f;
    float traction_blend = 1.0f;
    float drive_force = 0.0f;
    float drive_weight = 0.0f;
    float drive_denominator = 0.5f;
    float slope_aid = 0.0f;
    Vec3 right{1.0f, 0.0f, 0.0f};
    Vec3 forward{0.0f, 0.0f, 1.0f};
    Vec3 gravity{0.0f, -1.0f, 0.0f};
};

struct TireResult {
    Vec3 force{};
    Vec3 forward{0.0f, 0.0f, 1.0f};
    // Caller accumulates double(absolute_lateral_speed) * travel + total, then
    // stores to float, as the original does; do not round that product first.
    float absolute_lateral_speed = 0.0f;
};

struct WheelStepInput {
    WheelContact contact{};
    float compression = 0.0f;
    float wheel_extent = 0.0f;
    float base_lateral_friction = 0.0f;
    Vec3 world_point{};
};

struct FourWheelStepInput {
    float dt = 0.0f;
    float mass = 0.0f;
    float stiffness = 0.0f;
    float damping = 0.0f;
    float smoothing = 0.0f;
    bool stick = false;
    Vec3 body_position{};
    WheelFrame body_frame{};
    Vec3 road_up{0.0f, 1.0f, 0.0f};
    Vec3 gravity{0.0f, -1.0f, 0.0f};
    float steer_angle = 0.0f;
    float rear_drive_bias = 0.5f;
    float drive_force = 0.0f;
    float slip_cone = 0.0f;
    float throttle = 0.0f;
    float equalisation = 0.0f;
    float grip_reduction = 0.0f;
    float override_load = 0.0f;
    float traction_timer = 0.0f;
    float traction_blend = 1.0f;
    float slope_aid = 0.0f;
    std::array<WheelStepInput, 4> wheels{};
};

struct WheelStepResult {
    WheelFrame frame{};
    SuspensionResult suspension{};
    TireResult tire{};
    float drive_weight = 0.0f;
    bool applied = false;
};

struct FourWheelStepResult {
    std::array<WheelStepResult, 4> wheels{};
    float drive_denominator = 0.5f;
    int contact_count = 0;
    float positive_load_total = 0.0f;
    float smoothed_load_total = 0.0f;
    float lateral_speed_travel_total = 0.0f;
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

// Core handling helpers (gaVehiclePhys::phys_calcSteerAngle, phys_calcGrip,
// phys_calcLatFriction, phys_calcForwardFriction, shouldStickToTrack).
float compute_steer_limit(const SteeringParams& params,
                          float speed,
                          float drift = 0.0f,
                          float input = 0.0f,
                          float drift_bias = 0.0f);

float compute_steering_angle(const SteeringParams& params,
                             float exit_angle_degrees,
                             float speed,
                             float drift,
                             float bias,
                             float input,
                             float self_steer,
                             const Vec3& velocity,
                             const Vec3& forward);

float compute_grip(float angle_degrees, float slip_cone);

float compute_lateral_friction(const FrictionParams& params,
                               int surface,
                               float throttle,
                               float steering,
                               float drift,
                               float brake,
                               float lanes);

float compute_forward_friction(const FrictionParams& params,
                               bool parked,
                               float speed,
                               float drift,
                               float brake,
                               int sand_contacts,
                               const Vec3& velocity);

bool should_stick_to_track(std::uint32_t node_flags,
                           bool on_ramp,
                           bool release_for_track_angle);

// Per-wheel suspension (suspension portion of gaVehiclePhys::phys_applySuspAndTyreForces_HI).
float suspension_gradient_cosine();

SuspensionResult compute_wheel_suspension(const SuspensionInput& input,
                                          float previous_load);

// Drive weight allocation and combined tire forces (force assembly in phys_applySuspAndTyreForces_HI).
float compute_wheel_drive_weight(int wheel_index,
                                 float rear_bias,
                                 float compression,
                                 float wheel_extent,
                                 bool stick,
                                 const Vec3& body_up,
                                 const Vec3& contact_normal);

WheelDriveWeights compute_wheel_drive_weights(float rear_bias,
                                              const std::array<float, 4>& compressions,
                                              const std::array<float, 4>& wheel_extents,
                                              bool stick,
                                              const Vec3& body_up,
                                              const std::array<Vec3, 4>& contact_normals);

TireResult compute_wheel_tire_forces(const SuspensionInput& suspension_input,
                                     const SuspensionResult& suspension_result,
                                     const TireInput& tire_input);

// Integrated 4-wheel step wiring compute_steered_wheel_frame -> compute_wheel_suspension ->
// compute_wheel_tire_forces -> apply_wheel_contact_force onto RigidBodyState.
FourWheelStepResult apply_four_wheel_forces(RigidBodyState& body,
                                            const FourWheelStepInput& input,
                                            std::array<float, 4>& previous_smoothed_loads);

// Auto-pace pedal controller (gaPlayerLocal::calcAutoAccelBrake / gaPlayerLocal::tickInput).
struct Pedals {
    float accelerator = 0.0f;
    float brake = 0.0f;
};

Pedals auto_accel_brake(float target, float speed, bool race_active, bool on_ramp);

float manual_speed_offset(bool automatic, float accelerator, float brake, float pace_speed);

// Target-speed pace spring controller (gaPlayerLocal::tickTargetSpeed).
struct PaceState {
    Spring spring{};
    float target_speed = 0.0f;
};

struct PaceInput {
    float dt = 0.0f;
    float pace_speed = 0.0f;
    float speed = 0.0f;
    float distance_to_marker = 0.0f;
    float desired_offset = 0.0f;
    float vehicle_offset = 0.0f;
    float top_speed = 0.0f;
    Vec3 velocity{};
    Vec3 gravity_direction{0.0f, -1.0f, 0.0f};
    bool marker_active = false;
    bool speed_override = false;
    bool on_ramp = false;
};

struct PaceResult {
    Vec3 velocity{};
    bool apply_velocity = false;
};

PaceResult tick_target_speed(PaceState& state, const PaceInput& input);

// Track lane width interpolation (gaNodeTracker::getNumLanes_DAT).
float compute_lane_count(bool has_both_nodes,
                         float left0,
                         float right0,
                         float left1,
                         float right1,
                         float t);

// Vehicle input smoothing and drift latch state machine (gaVehiclePhys::phys_tickInputs).
struct InputTuning {
    float steer_onset = 0.0f;
    float drift_delay = 0.0f;
    float drift_onset = 0.0f;
    float drift_release = 0.0f;
    float drift_hold = 0.0f;
};

struct VehicleInput {
    float accelerator = 0.0f;
    float brake = 0.0f;
    float steer = 0.0f;
    float auxiliary = 0.0f;
    bool drift_pressed = false;
    bool disabled = false;
};

struct VehicleInputState {
    float steering = 0.0f;
    float auxiliary = 0.0f;
    float pedal = 0.0f;
    float button_blend = 0.0f;
    float latch = 0.0f;
    float drift_timer = 0.0f;
    float held_blend = 0.0f;
    float latch_timer = 0.0f;
    float drift = 0.0f;
    float peak_drift = 0.0f;
    bool exited = false;
    float lateral_acceleration = 0.0f;
    float track_angle = 0.0f;
};

void tick_vehicle_inputs(VehicleInputState& state,
                         VehicleInput& input,
                         const InputTuning& tuning,
                         float dt,
                         const Vec3& tangent0,
                         const Vec3& tangent1,
                         const Vec3& tangent2);

// Drive impulse and gearbox force (gaVehiclePhys::phys_tickDrive).
struct DriveImpulse {
    float drive_force = 0.0f;
    float cached_speed = 0.0f;
    Vec3 direction{};
    Vec3 impulse{};
    bool applied = false;
};

DriveImpulse tick_drive(float mass,
                        float gear_torque,
                        float speed,
                        float player_offset,
                        float player_boost,
                        int contact_count,
                        bool full_forward,
                        const Vec3& forward,
                        const Vec3& normal,
                        float dt);

// Skid smoke/burnout/braking outputs (gaVehiclePhys::phys_calcSkid).
struct SkidState {
    float smoke = 0.0f;
    float burnout = 0.0f;
    float braking = 0.0f;
};

SkidState compute_skid_state(float lateral_total,
                             float speed,
                             float pedal,
                             float drift,
                             int contacts,
                             int gear);

// Skid speedup center force (gaVehiclePhys::phys_applySkidSpeedup).
struct SkidForce {
    Vec3 force{};
    bool applied = false;
};

SkidForce compute_skid_speedup(float mass,
                               float coefficient,
                               float lateral_speed,
                               int contacts,
                               const Vec3& right,
                               const Vec3& response,
                               const Vec3& velocity,
                               const Vec3& forward,
                               const Vec3& boost_direction);

// Yaw damping, tire torque cancellation, and drift bias (gaVehiclePhys::phys_applyYawDamping).
struct YawState {
    float response_latch = 0.0f;
    float steering_bias = 0.0f;
};

struct YawInput {
    float dt = 0.0f;
    float travel = 0.0f;
    float damping0 = 0.0f;
    float damping1 = 0.0f;
    float lateral_acceleration = 0.0f;
    float lateral_speed = 0.0f;
    float drift = 0.0f;
    int contacts = 0;
    float angle_limit2 = 0.0f;
    float angle_limit3 = 0.0f;
    float lanes = 0.0f;
    Vec3 up{0.0f, 1.0f, 0.0f};
    Vec3 right{1.0f, 0.0f, 0.0f};
    Vec3 track_right{1.0f, 0.0f, 0.0f};
    Vec3 angular_velocity{};
    Vec3 tire_torque{};
};

struct YawResult {
    Vec3 angular_velocity{};
    Vec3 torque{};
    bool apply_angular_velocity = false;
    bool apply_torque = false;
};

YawResult compute_yaw_damping(YawState& state, const YawInput& input);

// Thin RigidBodyState integration helpers for pace, skid speedup, and yaw damping outputs.
bool apply_pace_result(RigidBodyState& body, const PaceResult& result);
bool apply_skid_force(RigidBodyState& body, const SkidForce& skid);
bool apply_yaw_result(RigidBodyState& body, const YawResult& yaw);

} // namespace rr::recovered::vehicle
