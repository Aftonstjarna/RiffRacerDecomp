#pragma once
// Integrated Tier-3 behavioral recovery for Riff Racer vehicle rigid-body, suspension,
// tire force, and handling calculations.
// Offset, RVA, and arithmetic evidence recorded from Game.exe (SHA-256 2d1af8a0...a58e2),
// ReRiff/NativeLinux/reference/vehicle-{body,angular,force}-access.asm,
// ReRiff/NativeLinux/reference/vehicle-behavior-methods.json,
// ReRiff/NativeLinux/vehicle_{suspension,tires,behavior}.hpp,
// Decomp/native/physics_allocation_release.S,
// Decomp/native/vector3_normalize.S,
// Decomp/native/matrix_row_pointer.S,
// Decomp/native/matrix_basis_from_vectors.S,
// Decomp/native/matrix3_absolute.S,
// Decomp/recovered/batches/source-{384,514,530,532,569,576,577,579,590,591,610,690,765,1348},
// gaVehiclePhys.phys_applySuspAndTyreForces_HI / elMatrix.{setToYRotMatrix,operator*=}.
// Tier-3 classification: high_level_unmatched (0 compiler-built matching-byte credit).
#include "../common/types.hpp"
#include <array>
#include <cstddef>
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
inline constexpr std::uint32_t kMatrix3IdentityConstructRva = 0x22650u;    // source-1348
inline constexpr std::uint32_t kMatrix3IdentityInitRva = 0x22700u;         // source-765
inline constexpr std::uint32_t kVector3NormalizeRva = 0x26D90u;            // vector3_normalize.S
inline constexpr std::uint32_t kVector3ConstructRefsRva = 0x26F00u;        // source-384
inline constexpr std::uint32_t kMatrix3ConstructRefsRva = 0x26F30u;        // source-532
inline constexpr std::uint32_t kMatrixColumn3ExtractRva = 0x26FA0u;        // source-530
inline constexpr std::uint32_t kMatrix64CopyRva = 0x26FD0u;                // source-514
inline constexpr std::uint32_t kAffine48ToMatrix64Rva = 0x271A0u;          // source-579
inline constexpr std::uint32_t kVector3DotSseRva = 0x383E0u;               // source-569
inline constexpr std::uint32_t kMatrixRowPointerRva = 0x38410u;            // matrix_row_pointer.S
inline constexpr std::uint32_t kMatrix48InitializeBasisRva = 0x38420u;     // source-577
inline constexpr std::uint32_t kMatrix64InitializeBasisRva = 0x38480u;     // source-576
inline constexpr std::uint32_t kPhysicsAllocationReleaseRva = 0x38540u;    // physics_allocation_release.S
inline constexpr std::uint32_t kBodyConstructionRecordInitRva = 0x38560u;  // source-610
inline constexpr std::uint32_t kMatrixScaledVectorAccumRva = 0x385F0u;     // source-590
inline constexpr std::uint32_t kBodyVectorPairAccumRva = 0x386F0u;         // source-591
inline constexpr std::uint32_t kMatrixBasisFromVectorsRva = 0x582A0u;      // matrix_basis_from_vectors.S
inline constexpr std::uint32_t kMatrix3CopyStorageRva = 0x67E10u;          // source-690
inline constexpr std::uint32_t kMatrix3AbsoluteRva = 0x7AD90u;             // matrix3_absolute.S

// Exact .rdata epsilon constant at VA 0xA0641C (0x358637BD = 1.0e-6f) used by
// vector3_normalize.S (VA 0x426D90).
inline constexpr float kVectorNormalizeEpsilon = 1.0e-6f;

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

// Padded 16-byte 3D vector storage (VA 0x426f00 / 0x426fa0).
struct PaddedVec3 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float pad = 0.0f;
};
static_assert(sizeof(PaddedVec3) == 16, "PaddedVec3 size");

// 48-byte 3x4 padded basis storage (VA 0x426f30 / 0x426fa0 / 0x438420).
struct Matrix48 {
    float rows[3][4]{};
};
static_assert(sizeof(Matrix48) == 48, "Matrix48 size");

// Explicit hooks for physics_allocation_release.S (VA 0x438540).
using PhysicsFreeCallbackFn = void (*)(void* block, void* user_data);

struct PhysicsAllocationHooks {
    std::uint32_t* free_count = nullptr;
    PhysicsFreeCallbackFn free_callback = nullptr;
    void* user_data = nullptr;
};

// 0x88-byte rigid-body construction record (source-610, VA 0x438560).
struct BodyConstructionRecord {
    float scalar = 0.0f;            // +0x00 (original XMM1 input)
    std::uint32_t owner = 0u;       // +0x04
    Mat4 basis{};                   // +0x08..+0x47 (three-axis basis; entry 15 = 0.0f)
    std::uint32_t descriptor = 0u;  // +0x48
    std::uint8_t vector[16]{};      // +0x4C..+0x5B (bit-preserving copy)
    float field_5c = 0.0f;          // +0x5C
    float field_60 = 0.0f;          // +0x60
    float field_64 = 0.0f;          // +0x64
    float field_68 = 0.0f;          // +0x68
    float field_6c = 0.0f;          // +0x6C
    float field_70 = 0.0f;          // +0x70
    std::uint8_t flag_74 = 0u;      // +0x74
    std::uint8_t untouched_75[3]{}; // +0x75..+0x77 (preserved verbatim)
    float field_78 = 0.0f;          // +0x78
    float field_7c = 0.0f;          // +0x7C
    float field_80 = 0.0f;          // +0x80
    float field_84 = 0.0f;          // +0x84
};
static_assert(sizeof(BodyConstructionRecord) == 0x88, "BodyConstructionRecord size");
static_assert(offsetof(BodyConstructionRecord, basis) == 0x08, "basis offset");
static_assert(offsetof(BodyConstructionRecord, descriptor) == 0x48, "descriptor offset");
static_assert(offsetof(BodyConstructionRecord, vector) == 0x4C, "vector offset");
static_assert(offsetof(BodyConstructionRecord, flag_74) == 0x74, "flag_74 offset");
static_assert(offsetof(BodyConstructionRecord, field_84) == 0x84, "field_84 offset");

/// Constructs a 16-byte padded vector by sequential raw 32-bit representation
/// copies from (a, b, c) and zeroing pad, preserving alias order (source-384, VA 0x426f00).
PaddedVec3* construct_vector3_from_refs(PaddedVec3* dst,
                                        const float& a,
                                        const float& b,
                                        const float& c);

/// Constructs a 48-byte Matrix48 by sequential raw 32-bit representation copies
/// from nine references, zeroing padding words at offsets 12, 28, and 44 in order
/// (source-532, VA 0x426f30).
Matrix48* construct_matrix48_from_refs(Matrix48* dst,
                                       const float& a,
                                       const float& b,
                                       const float& c,
                                       const float& d,
                                       const float& e,
                                       const float& f,
                                       const float& g,
                                       const float& h,
                                       const float& i);

/// Extracts column `column` from a 48-byte matrix into 16-byte output storage,
/// zeroing word 3 first and preserving original load/store overlap ordering
/// (source-530, VA 0x426fa0).
void* extract_matrix48_column_bytes(const void* matrix48, void* output16, std::uint32_t column);
PaddedVec3* extract_matrix48_column(const Matrix48* matrix,
                                    PaddedVec3* output,
                                    std::uint32_t column);

/// Copies 64 bytes as four sequential 16-byte snapshots, preserving unaligned
/// and overlapping MOVDQU transfer order (source-514, VA 0x426fd0).
void* copy_matrix64_bytes(void* dst64, const void* src64);
Mat4* copy_matrix64(Mat4* dst, const void* src64);

/// Converts a 48-byte column-major affine matrix + translation into a 64-byte
/// matrix: writes translation row (+48..+63) first, then snapshots transposed
/// 3x3 basis with zero fourth column and writes +0..+47 (source-579, VA 0x4271a0).
void* affine48_to_matrix64_bytes(void* dst64, const void* src48);
Mat4* affine48_to_matrix64(Mat4* dst, const Matrix3x4& src);

/// Three-component scalar IEEE-754 dot product in exact (rhs.y*lhs.y + rhs.x*lhs.x)
/// + rhs.z*lhs.z operand and association order (source-569, VA 0x4383e0).
float vector3_dot_sse(const Vec3& lhs, const Vec3& rhs);

/// Initializes a 48-byte Matrix48 to three padded unit-diagonal basis rows
/// (source-577, VA 0x438420).
void initialize_matrix48_basis(Matrix48* matrix);

/// Initializes a 64-byte Mat4 to a three-axis basis with entries 0, 5, 10 set to
/// 1.0f and all remaining entries (including entry 15) set to +0.0f
/// (source-576, VA 0x438480).
void initialize_matrix64_basis(Mat4* matrix);

/// Releases a physics allocation when non-null: increments *hooks.free_count
/// before invoking hooks.free_callback(block, hooks.user_data)
/// (Decomp/native/physics_allocation_release.S, VA 0x438540).
void release_physics_allocation(void* block, const PhysicsAllocationHooks& hooks);

/// Initializes a 0x88-byte BodyConstructionRecord, snapshotting 16 vector bytes
/// after owner/descriptor/scalar stores, leaving untouched_75 intact, and
/// initializing basis via initialize_matrix64_basis (source-610, VA 0x438560).
BodyConstructionRecord* initialize_body_construction_record(BodyConstructionRecord* record,
                                                            float value,
                                                            std::uint32_t owner_token,
                                                            std::uint32_t descriptor_token,
                                                            const void* vector_source);

/// Accumulates inverse_inertia_world * vector scaled by angular_factor into
/// body.angular_velocity using exact ((row.y*y + row.x*x) + row.z*z) association
/// without waking the body (source-590, VA 0x4385f0).
void accumulate_scaled_matrix_vector(RigidBodyState& body, const Vec3& vector);

/// Accumulates linear and angular impulses into body.linear_velocity and
/// body.angular_velocity when body.inverse_mass != 0.0f (NaN proceeds), reloading
/// vector after linear_velocity stores and delegating angular accumulation to
/// accumulate_scaled_matrix_vector (source-591, VA 0x4386f0).
void accumulate_body_vector_pair(RigidBodyState& body, const Vec3& vector, const Vec3& arm);

// Explicit hooks for vector3_normalize.S (VA 0x426D90),
// matrix_basis_from_vectors.S (VA 0x4582A0), and matrix3_absolute.S (VA 0x47AD90).
using FloatUnaryCallbackFn = float (*)(float value, void* user_data);
using NormalizeVector3Fn = void (*)(Vec3* vec, void* user_data);

struct Vector3NormalizeHooks {
    FloatUnaryCallbackFn abs_fn = nullptr;  // VA 0x426CF0 (defaults to abs_float semantics)
    FloatUnaryCallbackFn sqrt_fn = nullptr; // VA 0x426D60 (defaults to sqrt_float_bridge semantics)
    void* user_data = nullptr;
};

struct MatrixBasisHooks {
    NormalizeVector3Fn normalize_vec3 = nullptr; // VA 0x426D90 (defaults to normalize_vector3)
    void* user_data = nullptr;
};

struct MatrixAbsoluteHooks {
    FloatUnaryCallbackFn abs_fn = nullptr; // VA 0x426CF0 (defaults to abs_float semantics)
    void* user_data = nullptr;
};

/// Initializes twelve consecutive floats of a Matrix3x4 to a 3x3 identity basis
/// followed by three positive zeros and returns dst (source-1348, VA 0x422650).
Matrix3x4* construct_matrix3x4_identity(Matrix3x4* dst);

/// Resets twelve consecutive floats of a Matrix3x4 to a 3x3 identity basis
/// followed by three positive zeros without reading prior contents
/// (source-765, VA 0x422700).
void initialize_matrix3x4_identity(Matrix3x4* dst);

/// Normalizes a 3D vector in place using exact VA 0x426D90 semantics:
/// checks |x|, |y|, |z| sequentially against kVectorNormalizeEpsilon (1.0e-6f at
/// VA 0xA0641C; NaN takes the non-degenerate branch); if all three are <= epsilon,
/// writes (0.0f, 0.0f, 1.0f); otherwise scales by 1.0 / sqrt((y*y + x*x) + z*z)
/// (Decomp/native/vector3_normalize.S, VA 0x426D90).
void normalize_vector3(Vec3* vec, const Vector3NormalizeHooks& hooks = {});

/// Returns base + (row_index << 4) using 32-bit shift semantics for 16-byte
/// matrix rows (Decomp/native/matrix_row_pointer.S, VA 0x438410).
void* matrix48_row_pointer_bytes(void* base, std::uint32_t row_index);
const void* matrix48_row_pointer_bytes(const void* base, std::uint32_t row_index);
float* matrix48_row_pointer(Matrix48* matrix, std::uint32_t row_index);
const float* matrix48_row_pointer(const Matrix48* matrix, std::uint32_t row_index);

/// Builds an orthonormal 3x3 basis in Matrix3x4 values[0..8] from forward and up
/// vectors without modifying trailing values[9..11]: copies forward to row 2 and
/// normalizes, sets row 0 = normalize(cross(up, row 2)), and sets row 1 =
/// cross(row 2, row 0) in exact original operand order
/// (Decomp/native/matrix_basis_from_vectors.S, VA 0x4582A0).
void build_matrix_basis_from_vectors(Matrix3x4* dst,
                                     const Vec3& forward,
                                     const Vec3& up,
                                     const MatrixBasisHooks& hooks = {});

/// Copies 48 bytes (three 16-byte rows including padding) as twelve sequential
/// 32-bit DWORD transfers, preserving forward overlap propagation and raw bit
/// patterns (source-690, VA 0x467E10).
void copy_matrix48_storage_bytes(void* dst48, const void* src48);
void copy_matrix48_storage(Matrix48* dst, const Matrix48* src);

/// Computes componentwise abs_float (VA 0x426CF0) on a 3x3 padded Matrix48 in
/// exact reverse input order (rows[2][2] down to rows[0][0]) before writing any
/// output field, zeroing padding words rows[0..2][3] and returning dst
/// (Decomp/native/matrix3_absolute.S, VA 0x47AD90).
Matrix48* matrix48_absolute(const Matrix48* src,
                            Matrix48* dst,
                            const MatrixAbsoluteHooks& hooks = {});

} // namespace rr::recovered::vehicle
