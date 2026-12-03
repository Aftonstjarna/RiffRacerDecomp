#include "vehicle.hpp"
#include <algorithm>
#include <cmath>

namespace rr::recovered::vehicle {

namespace {

inline Vec3 scale_components(const Vec3& a, const Vec3& b) {
    return Vec3{a.x * b.x, a.y * b.y, a.z * b.z};
}

inline Vec3 cross_product(const Vec3& a, const Vec3& b) {
    return Vec3{
        a.y * b.z - a.z * b.y,
        a.z * b.x - a.x * b.z,
        a.x * b.y - a.y * b.x,
    };
}

inline float original_dot(const Vec3& a, const Vec3& b) {
    return static_cast<float>(static_cast<double>(a.y) * b.y +
                              static_cast<double>(a.x) * b.x +
                              static_cast<double>(a.z) * b.z);
}

inline float original_length(const Vec3& v) {
    return static_cast<float>(std::sqrt(static_cast<double>(static_cast<float>(
        static_cast<double>(v.x) * v.x + static_cast<double>(v.y) * v.y +
        static_cast<double>(v.z) * v.z))));
}

inline Vec3 original_cross(const Vec3& a, const Vec3& b) {
    return Vec3{
        static_cast<float>(static_cast<double>(a.y) * b.z - static_cast<double>(a.z) * b.y),
        static_cast<float>(static_cast<double>(a.z) * b.x - static_cast<double>(a.x) * b.z),
        static_cast<float>(static_cast<double>(b.y) * a.x - static_cast<double>(b.x) * a.y),
    };
}

inline Vec3 track_add(const Vec3& a, const Vec3& b) {
    return Vec3{a.x + b.x, a.y + b.y, a.z + b.z};
}

inline Vec3 track_sub(const Vec3& a, const Vec3& b) {
    return Vec3{a.x - b.x, a.y - b.y, a.z - b.z};
}

inline Vec3 track_scale(const Vec3& a, float b) {
    return Vec3{a.x * b, a.y * b, a.z * b};
}

inline Vec3 track_normalize(const Vec3& v) {
    if (std::fabs(v.x) <= 1e-6f && std::fabs(v.y) <= 1e-6f && std::fabs(v.z) <= 1e-6f) {
        return Vec3{0.0f, 0.0f, 1.0f};
    }
    const float squared = (v.y * v.y + v.x * v.x) + v.z * v.z;
    const float length = static_cast<float>(std::sqrt(static_cast<double>(squared)));
    return track_scale(v, 1.0f / length);
}

inline float tire_acos(float value) {
    return static_cast<float>(std::acos(static_cast<double>(std::clamp(value, -1.0f, 1.0f))));
}

inline Vec3 tire_perpendicular(const Vec3& value, const Vec3& normal) {
    return track_sub(value, track_scale(normal, original_dot(normal, value)));
}

inline float dead_zone(float value, float low, float high) {
    const bool negative = value < 0.0f;
    if (negative) {
        value = -value;
    }
    const float result =
        (value <= low) ? 0.0f
                       : ((value >= high)
                              ? 1.0f
                              : static_cast<float>((static_cast<double>(value) - low) /
                                                   (static_cast<double>(high) - low)));
    return negative ? -result : result;
}

inline void move_towards(float& value, float target, float step) {
    if (value > target) {
        value = static_cast<float>(static_cast<double>(value) - step);
        if (value <= target) {
            value = target;
        }
    } else {
        value = static_cast<float>(static_cast<double>(value) + step);
        if (value >= target) {
            value = target;
        }
    }
}

} // namespace

RigidBodyView to_view(const RigidBodyState& body) {
    return RigidBodyView{
        body.linear_velocity,
        body.angular_velocity,
        body.activation_state,
        body.deactivation_timer,
    };
}

void wake_body(RigidBodyState& body) {
    if ((body.collision_flags & kStaticOrKinematicFlags) == 0u) {
        if (body.activation_state != kActivationDisableDeactivation &&
            body.activation_state != kActivationDisableSimulation) {
            body.activation_state = kActivationActive;
        }
        body.deactivation_timer = 0.0f;
    }
}

Vec3 get_linear_velocity(const RigidBodyState& body) {
    return body.linear_velocity;
}

void set_linear_velocity(RigidBodyState& body, const Vec3& velocity) {
    wake_body(body);
    body.linear_velocity = velocity;
}

Vec3 get_angular_velocity(const RigidBodyState& body) {
    return body.angular_velocity;
}

void set_angular_velocity(RigidBodyState& body, const Vec3& angular_velocity) {
    wake_body(body);
    body.angular_velocity = angular_velocity;
}

Vec3 get_total_force(const RigidBodyState& body) {
    return body.total_force;
}

Vec3 get_total_torque(const RigidBodyState& body) {
    return body.total_torque;
}

void apply_force_at_position(RigidBodyState& body, const Vec3& force, const Vec3& rel_pos) {
    // RVA 0x3B660 wakes eligible bodies unconditionally before evaluating force.
    wake_body(body);

    const Vec3 scaled = scale_components(body.linear_factor, force);
    body.total_force.x = scaled.x + body.total_force.x;
    body.total_force.y = scaled.y + body.total_force.y;
    body.total_force.z = scaled.z + body.total_force.z;

    const Vec3 raw_torque = cross_product(rel_pos, scaled);
    const Vec3 scaled_torque = scale_components(raw_torque, body.angular_factor);
    body.total_torque.x = body.total_torque.x + scaled_torque.x;
    body.total_torque.y = scaled_torque.y + body.total_torque.y;
    body.total_torque.z = scaled_torque.z + body.total_torque.z;
}

void apply_torque(RigidBodyState& body, const Vec3& torque) {
    // RVA 0x3BB50 deliberately does not wake the body.
    const Vec3 scaled = scale_components(body.angular_factor, torque);
    body.total_torque.x = body.total_torque.x + scaled.x;
    body.total_torque.y = body.total_torque.y + scaled.y;
    body.total_torque.z = body.total_torque.z + scaled.z;
}

Vec3 convert_linear_impulse_to_accel(const RigidBodyState& body, const Vec3& impulse) {
    const Vec3 scaled = scale_components(body.linear_factor, impulse);
    return Vec3{
        scaled.x * body.inverse_mass,
        scaled.y * body.inverse_mass,
        scaled.z * body.inverse_mass,
    };
}

Vec3 convert_torque_impulse_to_ang_accel(const RigidBodyState& body, const Vec3& torque_impulse) {
    auto row_dot = [&](std::size_t row_idx, float factor) -> float {
        const Vec3& row = body.inverse_inertia_world[row_idx];
        const float sum = (row.y * torque_impulse.y + row.x * torque_impulse.x) +
                          row.z * torque_impulse.z;
        return factor * sum;
    };
    return Vec3{
        row_dot(0, body.angular_factor.x),
        row_dot(1, body.angular_factor.y),
        row_dot(2, body.angular_factor.z),
    };
}

WheelFrame compute_steered_wheel_frame(const WheelFrame& body_frame, float steer_angle) {
    const float s = static_cast<float>(std::sin(static_cast<double>(steer_angle)));
    const float c = static_cast<float>(std::cos(static_cast<double>(steer_angle)));
    const float neg_s = -s;

    WheelFrame steered;
    steered.right = Vec3{
        c * body_frame.right.x + neg_s * body_frame.forward.x,
        c * body_frame.right.y + neg_s * body_frame.forward.y,
        c * body_frame.right.z + neg_s * body_frame.forward.z,
    };
    steered.up = body_frame.up;
    steered.forward = Vec3{
        s * body_frame.right.x + c * body_frame.forward.x,
        s * body_frame.right.y + c * body_frame.forward.y,
        s * body_frame.right.z + c * body_frame.forward.z,
    };
    return steered;
}

WheelFrame compute_steered_wheel_frame(const Matrix3x4& body_transform, float steer_angle) {
    const WheelFrame body_frame{
        Vec3{body_transform.values[0], body_transform.values[1], body_transform.values[2]},
        Vec3{body_transform.values[3], body_transform.values[4], body_transform.values[5]},
        Vec3{body_transform.values[6], body_transform.values[7], body_transform.values[8]},
    };
    return compute_steered_wheel_frame(body_frame, steer_angle);
}

bool apply_wheel_contact_force(RigidBodyState& body,
                               const WheelContact& contact,
                               const Vec3& force,
                               const Vec3& body_position) {
    if (!contact.in_contact) {
        return false;
    }
    const Vec3 rel_pos{
        contact.contact_point.x - body_position.x,
        contact.contact_point.y - body_position.y,
        contact.contact_point.z - body_position.z,
    };
    apply_force_at_position(body, force, rel_pos);
    return true;
}

float Spring::tick(float target, float dt) {
    const float acceleration = static_cast<float>(
        (static_cast<double>(target) - position) * stiffness -
        static_cast<double>(friction) * velocity);
    velocity = static_cast<float>(static_cast<double>(acceleration) * dt + velocity);
    position = static_cast<float>(static_cast<double>(velocity) * dt + position);
    return position;
}

float matching_friction(float stiffness) {
    constexpr std::array<float, 30> friction{
        6.0f,  8.0f,  10.0f, 11.5f, 12.5f, 14.0f, 15.0f, 15.5f, 16.5f, 17.5f,
        18.5f, 19.0f, 19.5f, 20.5f, 21.0f, 21.5f, 22.5f, 23.0f, 23.5f, 23.5f,
        24.5f, 25.0f, 25.5f, 26.0f, 26.5f, 27.0f, 27.5f, 28.0f, 28.0f, 28.5f,
    };
    if (stiffness < 10.0f) {
        return static_cast<float>(
            static_cast<double>(static_cast<float>((static_cast<double>(stiffness) - 10.0) / 10.0)) *
                (friction[1] - static_cast<double>(friction[0])) +
            friction[0]);
    }
    for (std::size_t i = 0; i + 1 < friction.size(); ++i) {
        const float low = static_cast<float>((i + 1) * 10);
        const float high = low + 10.0f;
        if (stiffness < high) {
            return static_cast<float>(
                static_cast<double>(static_cast<float>((static_cast<double>(stiffness) - low) /
                                                       (static_cast<double>(high) - low))) *
                    (static_cast<double>(friction[i + 1]) - friction[i]) +
                friction[i]);
        }
    }
    const float extrapolated = static_cast<float>(static_cast<double>(friction.back()) * 2.0 - friction[15]);
    return static_cast<float>(
        static_cast<double>(static_cast<float>((static_cast<double>(stiffness) - 300.0) / (300.0 - 160.0))) *
            (static_cast<double>(extrapolated) - friction.back()) +
        friction.back());
}

float compute_steer_limit(const SteeringParams& params,
                          float speed,
                          float drift,
                          float input,
                          float drift_bias) {
    const float a = static_cast<float>(static_cast<double>(params.steer20) * 0.017453293005625408);
    const float b = static_cast<float>(static_cast<double>(params.steer100) * 0.017453293005625408);
    const float decay = (b == 0.0f) ? 0.0f : static_cast<float>((static_cast<double>(a) / b - 1.0) / 80.0);
    float mph = std::fabs(speed) * 2.2369363f;
    mph -= 20.0f;
    float result = (mph > 0.0f) ? static_cast<float>(static_cast<double>(a) / (static_cast<double>(decay) * mph + 1.0)) : a;
    const float extra = static_cast<float>(static_cast<double>(params.drift_extra) * 0.017453293005625408);
    result = std::max(0.0f, static_cast<float>(static_cast<double>(extra) * drift + static_cast<double>(result)));
    if (static_cast<double>(input) * drift_bias < 0.0) {
        result = static_cast<float>((1.0 - std::fabs(static_cast<double>(drift_bias))) * result);
    }
    return result;
}

float compute_steering_angle(const SteeringParams& params,
                             float exit_angle_degrees,
                             float speed,
                             float drift,
                             float bias,
                             float input,
                             float self_steer,
                             const Vec3& velocity,
                             const Vec3& forward) {
    const float raw_input = input;
    input = std::clamp(input, -1.0f, 1.0f);
    const float length_squared = static_cast<float>(
        static_cast<double>(velocity.x) * velocity.x +
        static_cast<double>(velocity.y) * velocity.y +
        static_cast<double>(velocity.z) * velocity.z);
    Vec3 heading = (length_squared < 1.0f) ? forward : track_normalize(velocity);
    heading = track_normalize(heading);
    float relative = static_cast<float>(
        static_cast<double>(static_cast<float>(std::atan2(static_cast<double>(heading.x),
                                                          static_cast<double>(heading.z)))) -
        static_cast<float>(std::atan2(static_cast<double>(forward.x),
                                      static_cast<double>(forward.z))));
    constexpr float tau = 6.2831854820251465f;
    relative = (relative >= 0.0f)
                   ? static_cast<float>(std::fmod(static_cast<double>(relative), static_cast<double>(tau)))
                   : static_cast<float>(static_cast<double>(tau) -
                                        static_cast<float>(std::fmod(static_cast<double>(-relative),
                                                                     static_cast<double>(tau))));
    if (static_cast<double>(relative) > 3.1415927410125732) {
        relative = static_cast<float>(static_cast<double>(relative) - 6.2831854820251465);
    }
    const float limit = compute_steer_limit(params, std::abs(speed), drift, raw_input, bias);
    const float wide = std::max(
        limit, static_cast<float>(static_cast<double>(exit_angle_degrees) * 0.017453293005625408));
    const float left = std::clamp(relative, -wide, -limit);
    const float right = std::clamp(relative, limit, wide);
    self_steer = std::clamp(self_steer, left, right);
    return (input < 0.0f)
               ? static_cast<float>((static_cast<double>(left) - self_steer) * (-input) + self_steer)
               : static_cast<float>((static_cast<double>(right) - self_steer) * input + self_steer);
}

float compute_grip(float angle_degrees, float slip_cone) {
    const float angle = (angle_degrees > 90.0f) ? static_cast<float>(180.0 - angle_degrees) : angle_degrees;
    if (slip_cone == 0.0f) {
        return 1.0f;
    }
    const float ratio = std::min(1.0f, static_cast<float>(static_cast<double>(angle) / slip_cone));
    const double remaining = 1.0 - ratio;
    return static_cast<float>(1.0 - remaining * remaining);
}

float compute_lateral_friction(const FrictionParams& params,
                               int surface,
                               float throttle,
                               float steering,
                               float drift,
                               float brake,
                               float lanes) {
    const float multiplier = (surface == kSurfaceDirt)    ? params.dirt
                           : (surface == kSurfaceSand)    ? params.sand
                           : (surface == kSurfaceWet)     ? params.wet
                           : (surface == kSurfaceIce)     ? params.ice
                           : (surface == kSurfaceGrass)   ? params.grass
                                                          : params.tarmac;
    const float base = static_cast<float>(static_cast<double>(multiplier) * params.grip);
    const float lift = std::min(1.0f, static_cast<float>(1.0 - throttle));
    float factor = static_cast<float>(
        static_cast<double>(static_cast<float>(
            static_cast<double>(std::abs(steering)) * static_cast<float>((1.0 - drift) * lift))) *
            (static_cast<double>(params.lift_off) - 1.0) +
        1.0);
    const float width = std::clamp(lanes - 2.0f, 0.0f, 1.0f);
    const float drift_grip = static_cast<float>(
        (static_cast<double>(params.drift3) - params.drift2) * width + params.drift2);
    factor = static_cast<float>((static_cast<double>(drift_grip) - factor) * drift + factor);
    factor = static_cast<float>((static_cast<double>(params.braking) - factor) * std::max(0.0f, brake) +
                                factor);
    return static_cast<float>(static_cast<double>(factor) * base);
}

float compute_forward_friction(const FrictionParams& params,
                               bool parked,
                               float speed,
                               float drift,
                               float brake,
                               int sand_contacts,
                               const Vec3& velocity) {
    if (parked) {
        const float xy = static_cast<float>(std::sqrt(static_cast<double>(static_cast<float>(
                             static_cast<double>(velocity.x) * velocity.x +
                             static_cast<double>(velocity.y) * velocity.y)))) /
                         10.0f;
        return static_cast<float>((static_cast<double>(params.brake_slow) - 100.0) *
                                      std::clamp(xy, 0.0f, 1.0f) +
                                  100.0);
    }
    float slow = (brake > 0.0f) ? static_cast<float>(static_cast<double>(params.brake_slow) * brake) : 0.0f;
    slow = static_cast<float>(static_cast<double>(params.drift_slow) * drift + slow);
    const float ground = static_cast<float>(
        static_cast<double>(static_cast<float>(sand_contacts)) * params.sand_slow + 0.0);
    return static_cast<float>(static_cast<double>(std::abs(speed)) * ground * 0.25 + slow);
}

bool should_stick_to_track(std::uint32_t node_flags,
                           bool on_ramp,
                           bool release_for_track_angle) {
    const bool force_stick = (node_flags & kNodeFlagForceStick) != 0u;
    if (!force_stick && on_ramp) {
        return false;
    }
    if ((node_flags & kNodeFlagReleaseStick) != 0u) {
        return false;
    }
    return force_stick || !release_for_track_angle;
}

float suspension_gradient_cosine() {
    return static_cast<float>(std::cos(0.6981317400932312));
}

SuspensionResult compute_wheel_suspension(const SuspensionInput& input, float previous_load) {
    float travel = input.compression;
    if (!input.stick) {
        travel = std::max(travel, 0.0f);
    } else if (static_cast<double>(travel) <= 0.0010000000474974513 - static_cast<double>(input.wheel_extent) * 0.5) {
        travel = 0.0f;
    }
    Vec3 normal = input.contact_normal;
    if (original_dot(normal, input.road_up) < suspension_gradient_cosine()) {
        normal = input.road_up;
    }
    const Vec3 velocity = track_add(input.velocity, original_cross(input.angular_velocity, input.world_point));
    float load = static_cast<float>(static_cast<double>(input.stiffness) * travel *
                                    original_dot(input.body_up, normal));
    const float smooth = (input.smoothing != 0.0f)
                             ? static_cast<float>(
                                   static_cast<double>(static_cast<float>(static_cast<double>(input.smoothing) * input.dt)) *
                                       (static_cast<double>(load) - previous_load) +
                                   previous_load)
                             : load;
    SuspensionResult result{
        travel,
        std::max(load, 0.0f),
        std::max(smooth, 0.0f),
        normal,
        velocity,
        Vec3{0.0f, 0.0f, 0.0f},
    };
    load = static_cast<float>(static_cast<double>(load) -
                              static_cast<double>(input.damping) * original_dot(velocity, normal));
    if (!input.stick) {
        load = std::max(load, 0.0f);
    }
    if (travel != 0.0f) {
        result.force = track_scale(normal, static_cast<float>(static_cast<double>(input.mass) * load));
    }
    return result;
}

float compute_wheel_drive_weight(int wheel_index,
                                 float rear_bias,
                                 float compression,
                                 float wheel_extent,
                                 bool stick,
                                 const Vec3& body_up,
                                 const Vec3& contact_normal) {
    const bool eligible =
        stick ? (static_cast<double>(compression) > 0.0010000000474974513 - static_cast<double>(wheel_extent) * 0.5)
              : (compression > 0.0f);
    if (!eligible || original_dot(body_up, contact_normal) < 0.0f) {
        return 0.0f;
    }
    return (wheel_index >= 2 ? rear_bias : static_cast<float>(1.0 - static_cast<double>(rear_bias))) * 0.5f;
}

WheelDriveWeights compute_wheel_drive_weights(float rear_bias,
                                              const std::array<float, 4>& compressions,
                                              const std::array<float, 4>& wheel_extents,
                                              bool stick,
                                              const Vec3& body_up,
                                              const std::array<Vec3, 4>& contact_normals) {
    WheelDriveWeights out;
    float sum = 0.0f;
    for (int i = 0; i < 4; ++i) {
        const std::size_t idx = static_cast<std::size_t>(i);
        out.weights[idx] = compute_wheel_drive_weight(
            i, rear_bias, compressions[idx], wheel_extents[idx], stick, body_up, contact_normals[idx]);
        sum += out.weights[idx];
    }
    out.denominator = std::max(sum, 0.5f);
    return out;
}

TireResult compute_wheel_tire_forces(const SuspensionInput& suspension_input,
                                     const SuspensionResult& suspension_result,
                                     const TireInput& tire_input) {
    Vec3 forward = track_normalize(tire_perpendicular(tire_input.forward, suspension_result.normal));
    const Vec3 heading = track_normalize(
        tire_perpendicular(suspension_result.point_velocity, suspension_result.normal));
    const float slope_cos = 0.0f - original_dot(suspension_result.normal, tire_input.gravity);
    float slope_blend = 0.0f;
    if (slope_cos < suspension_gradient_cosine()) {
        slope_blend = std::clamp(
            static_cast<float>((static_cast<double>(tire_acos(slope_cos)) - 0.6981317400932312) /
                               0.3490658700466156),
            0.0f, 1.0f);
    }
    float slip_grip = 1.0f;
    if (original_length(suspension_result.point_velocity) > 0.5f) {
        const float angle = static_cast<float>(
            static_cast<double>(tire_acos(original_dot(forward, heading))) * 57.29577791868205);
        slip_grip = compute_grip(angle, tire_input.slip_cone);
        if (tire_input.grip_reduction != 0.0f) {
            const float remaining = static_cast<float>(1.0 - static_cast<double>(tire_input.grip_reduction));
            slip_grip = static_cast<float>(
                static_cast<double>(static_cast<float>(static_cast<double>(remaining) * remaining)) *
                slip_grip);
        }
    }
    const float alignment = original_dot(suspension_input.body_up, suspension_result.normal);
    const float tilt = std::clamp(
        static_cast<float>(1.0 - static_cast<double>(tire_acos(alignment)) / 0.7853981852531433),
        0.2f, 1.0f);
    float load_blend = static_cast<float>(
        (1.0 - static_cast<double>(tire_input.equalisation)) *
            std::min(static_cast<float>(1.0 - static_cast<double>(tire_input.throttle)), 1.0f) +
        tire_input.equalisation);
    if (tire_input.contacts <= 0) {
        load_blend = 0.0f;
    }
    if (tire_input.override_load != 0.0f) {
        load_blend = 1.0f;
    }
    const float load = static_cast<float>(
        static_cast<double>(static_cast<float>(
            (9.375 - static_cast<double>(suspension_result.smoothed_load)) * load_blend +
            suspension_result.smoothed_load)) /
        250.0);
    float lateral = static_cast<float>(
        static_cast<double>(load) * slip_grip * tilt * (1.0 - static_cast<double>(slope_blend)) *
        tire_input.base_lateral_friction);
    lateral = std::min(lateral, 50.0f);
    if (tire_input.traction_timer <= 0.0f && tire_input.traction_blend < 1.0f) {
        lateral = static_cast<float>(
            static_cast<double>(static_cast<float>(
                static_cast<double>(std::clamp(tire_input.traction_blend, 0.0f, 1.0f)) *
                    0.9975000000558794 +
                0.0024999999441206455)) *
            lateral);
    }
    const Vec3 side = tire_perpendicular(tire_input.right, suspension_result.normal); // Deliberately not normalized.
    const float side_speed = original_dot(suspension_result.point_velocity, side);
    const float absolute = std::abs(side_speed);
    const float speed_step = static_cast<float>(
        static_cast<double>(lateral) * suspension_input.dt * static_cast<float>(tire_input.contacts));
    if (speed_step > absolute) {
        lateral = static_cast<float>(static_cast<double>(absolute) / speed_step * lateral);
    }
    if (side_speed > 0.0f) {
        lateral = 0.0f - lateral;
    }
    Vec3 force = track_add(
        suspension_result.force,
        track_scale(side, static_cast<float>(static_cast<double>(suspension_input.mass) * lateral)));
    if (tire_input.override_load == 0.0f && slope_blend > 0.0f) {
        const Vec3 down = track_normalize(tire_input.gravity);
        const Vec3 slope = track_normalize(tire_perpendicular(down, suspension_input.contact_normal));
        const float along = original_dot(forward, slope);
        if (along > 0.0f) {
            forward = track_sub(forward, track_scale(track_scale(slope, along), slope_blend));
        }
    }
    float drive = static_cast<float>(
        static_cast<double>(tire_input.drive_force) * tire_input.drive_weight /
        tire_input.drive_denominator);
    if (slope_cos > suspension_gradient_cosine()) {
        const float along = original_dot(forward, tire_input.gravity);
        drive = static_cast<float>(
            static_cast<double>(static_cast<float>(
                static_cast<double>(0.0f - along) * 37.5 * suspension_input.mass)) *
                tire_input.slope_aid * tire_input.drive_weight / tire_input.drive_denominator +
            drive);
    }
    force = track_add(force, track_scale(forward, drive));
    return TireResult{force, forward, absolute};
}

FourWheelStepResult apply_four_wheel_forces(RigidBodyState& body,
                                            const FourWheelStepInput& input,
                                            std::array<float, 4>& previous_smoothed_loads) {
    FourWheelStepResult result;
    std::array<float, 4> drive_weights{};
    float weight_sum = 0.0f;

    for (std::size_t i = 0; i < 4; ++i) {
        const WheelStepInput& wheel = input.wheels[i];
        if (!wheel.contact.in_contact) {
            continue;
        }
        ++result.contact_count;
        drive_weights[i] = compute_wheel_drive_weight(
            static_cast<int>(i),
            input.rear_drive_bias,
            wheel.compression,
            wheel.wheel_extent,
            input.stick,
            input.body_frame.up,
            wheel.contact.contact_normal);
        weight_sum += drive_weights[i];
    }
    result.drive_denominator = std::max(weight_sum, 0.5f);

    for (std::size_t i = 0; i < 4; ++i) {
        const WheelStepInput& wheel = input.wheels[i];
        const float wheel_steer = (i < 2) ? input.steer_angle : 0.0f;
        const WheelFrame frame = compute_steered_wheel_frame(input.body_frame, wheel_steer);
        result.wheels[i].frame = frame;
        result.wheels[i].drive_weight = drive_weights[i];

        if (!wheel.contact.in_contact) {
            result.wheels[i].applied = apply_wheel_contact_force(
                body, wheel.contact, Vec3{}, input.body_position);
            continue;
        }

        SuspensionInput susp_in;
        susp_in.dt = input.dt;
        susp_in.mass = input.mass;
        susp_in.stiffness = input.stiffness;
        susp_in.damping = input.damping;
        susp_in.smoothing = input.smoothing;
        susp_in.compression = wheel.compression;
        susp_in.wheel_extent = wheel.wheel_extent;
        susp_in.stick = input.stick;
        susp_in.body_up = input.body_frame.up;
        susp_in.road_up = input.road_up;
        susp_in.contact_normal = wheel.contact.contact_normal;
        susp_in.world_point = wheel.world_point;
        susp_in.velocity = body.linear_velocity;
        susp_in.angular_velocity = body.angular_velocity;

        const SuspensionResult susp = compute_wheel_suspension(susp_in, previous_smoothed_loads[i]);
        previous_smoothed_loads[i] = susp.smoothed_load;

        TireInput tire_in;
        tire_in.base_lateral_friction = wheel.base_lateral_friction;
        tire_in.slip_cone = input.slip_cone;
        tire_in.throttle = input.throttle;
        tire_in.equalisation = input.equalisation;
        tire_in.grip_reduction = input.grip_reduction;
        tire_in.contacts = result.contact_count;
        tire_in.override_load = input.override_load;
        tire_in.traction_timer = input.traction_timer;
        tire_in.traction_blend = input.traction_blend;
        tire_in.drive_force = input.drive_force;
        tire_in.drive_weight = drive_weights[i];
        tire_in.drive_denominator = result.drive_denominator;
        tire_in.slope_aid = input.slope_aid;
        tire_in.right = frame.right;
        tire_in.forward = frame.forward;
        tire_in.gravity = input.gravity;

        const TireResult tire = compute_wheel_tire_forces(susp_in, susp, tire_in);
        const bool applied = apply_wheel_contact_force(
            body, wheel.contact, tire.force, input.body_position);

        result.wheels[i].suspension = susp;
        result.wheels[i].tire = tire;
        result.wheels[i].applied = applied;
        result.positive_load_total += susp.positive_load;
        result.smoothed_load_total += susp.smoothed_load;
        result.lateral_speed_travel_total = static_cast<float>(
            static_cast<double>(tire.absolute_lateral_speed) * susp.travel +
            result.lateral_speed_travel_total);
    }

    return result;
}

Pedals auto_accel_brake(float target, float speed, bool race_active, bool on_ramp) {
    const float delta = static_cast<float>(static_cast<double>(target) - speed);
    const float range = (delta > 0.0f) ? 1.34112f : 4.4704f;
    const float feed = (speed / 44.704f) * 0.01f;
    float pedal = static_cast<float>(
        static_cast<double>(static_cast<float>(static_cast<double>(delta) / range)) + feed);
    if (race_active) {
        pedal = std::clamp(pedal, -1.0f, 1.0f);
    }
    return Pedals{std::max(0.0f, pedal), on_ramp ? 0.0f : std::max(0.0f, -pedal)};
}

float manual_speed_offset(bool automatic, float accelerator, float brake, float pace_speed) {
    if (automatic) {
        return 0.0f;
    }
    accelerator = std::clamp(accelerator, 0.0f, 1.0f);
    brake = std::clamp(brake, 0.0f, 1.0f);
    const float offset = static_cast<float>(
        static_cast<double>(accelerator) * 24.0 - static_cast<double>(brake) * 8.0 -
        (1.0 - accelerator) * 0.1875 * pace_speed);
    return (static_cast<double>(offset) + pace_speed < 0.0) ? -pace_speed : offset;
}

PaceResult tick_target_speed(PaceState& state, const PaceInput& input) {
    if (!input.marker_active) {
        return PaceResult{input.velocity, false};
    }
    const float delta = static_cast<float>(
        (static_cast<double>(input.pace_speed) - input.speed) * 0.10000000149011612);
    const float offset = input.vehicle_offset * 0.5f;
    const float error = static_cast<float>(
        static_cast<double>(delta) + input.distance_to_marker - input.desired_offset - offset - 1.0);
    if (state.spring.position == 0.0f) {
        state.spring.position = error;
    }
    const float filtered = state.spring.tick(error, input.dt);
    float fraction = static_cast<float>(
        static_cast<double>(filtered) / (filtered > 0.0f ? 100.0 : 10.0));
    fraction = dead_zone(std::clamp(fraction, -1.0f, 1.0f), 0.001f, 1.0f);
    const float range = (fraction > 0.0f) ? input.top_speed : 8.9408f;
    state.target_speed = std::clamp(
        static_cast<float>(static_cast<double>(range) * fraction + input.pace_speed),
        0.0f,
        input.top_speed);
    const Vec3 horizontal = track_sub(
        input.velocity,
        track_scale(input.gravity_direction,
                    original_dot(input.gravity_direction, input.velocity)));
    const float horizontal_speed = original_length(horizontal);
    if (input.speed_override) {
        state.target_speed = horizontal_speed;
    }
    if (error != 0.0f && !input.on_ramp && horizontal_speed > state.target_speed &&
        horizontal_speed > 0.001f) {
        return PaceResult{
            track_scale(input.velocity,
                        static_cast<float>(static_cast<double>(state.target_speed) /
                                           horizontal_speed)),
            true,
        };
    }
    return PaceResult{input.velocity, false};
}

float compute_lane_count(bool has_both_nodes,
                         float left0,
                         float right0,
                         float left1,
                         float right1,
                         float t) {
    if (!has_both_nodes) {
        return 3.0f;
    }
    const float left = static_cast<float>((static_cast<double>(left1) - left0) * t + left0);
    const float right = static_cast<float>((static_cast<double>(right1) - right0) * t + right0);
    return static_cast<float>(
        static_cast<double>(static_cast<float>(3.0 - (1.0 - left))) - (1.0 - right));
}

void tick_vehicle_inputs(VehicleInputState& state,
                         VehicleInput& input,
                         const InputTuning& tuning,
                         float dt,
                         const Vec3& tangent0,
                         const Vec3& tangent1,
                         const Vec3& tangent2) {
    if (input.disabled) {
        input.accelerator = 0.0f;
        input.brake = 0.0f;
        input.steer = 0.0f;
    }
    if ((static_cast<double>(input.steer) - state.steering) * state.steering < 0.0) {
        state.steering = input.steer;
    }
    const float onset = std::max(tuning.steer_onset, 0.0001f);
    move_towards(state.steering,
                 input.steer,
                 static_cast<float>(static_cast<double>(static_cast<float>(1.0 / onset)) * dt));
    move_towards(state.auxiliary, input.auxiliary, dt * 10.0f);
    float target = std::clamp(
        static_cast<float>(static_cast<double>(input.accelerator) -
                           static_cast<double>(input.brake) * 2.0),
        -2.0f,
        2.0f);
    move_towards(state.pedal,
                 target,
                 static_cast<float>(static_cast<double>(dt) * 6.666666507720947));
    state.track_angle = static_cast<float>(std::asin(static_cast<double>(std::clamp(
        original_dot(original_cross(tangent1, tangent0), tangent2), -1.0f, 1.0f))));
    const float button = input.drift_pressed ? 1.0f : 0.0f;
    target = button;
    float rate = static_cast<float>(
        1.0 / std::max(state.button_blend < button ? tuning.drift_onset
                                                   : std::abs(tuning.drift_release),
                       0.001f));
    move_towards(state.button_blend, button, static_cast<float>(static_cast<double>(dt) * rate));
    const float timer_blend = std::clamp(
        static_cast<float>((static_cast<double>(std::abs(state.drift_timer)) - tuning.drift_delay) /
                           tuning.drift_onset),
        0.0f,
        1.0f);
    state.button_blend = std::max(state.button_blend, timer_blend);
    if (tuning.drift_release <= 0.0f) {
        if (state.latch == 0.0f && (input.drift_pressed || state.button_blend > tuning.drift_hold)) {
            state.latch = (input.steer > 0.0f) ? -1.0f : ((input.steer < 0.0f) ? 1.0f : 0.0f);
            state.latch_timer = 0.0f;
            state.exited = false;
        }
        if (static_cast<double>(state.latch) * input.steer > 0.0) {
            if (state.latch != 0.0f) {
                state.exited = true;
            }
            state.latch = 0.0f;
        }
        if (static_cast<double>(state.latch) * input.steer < 0.0) {
            state.latch_timer = 0.0f;
        }
        if (state.latch != 0.0f &&
            static_cast<double>(state.latch) * state.lateral_acceleration > -2.0) {
            state.latch_timer = static_cast<float>(static_cast<double>(state.latch_timer) + dt);
            if (state.latch_timer > 0.0f) {
                state.latch = 0.0f;
            }
        } else {
            state.latch_timer = 0.0f;
        }
        if (state.latch != 0.0f) {
            target = 1.0f;
        }
        rate = static_cast<float>(
            1.0 / std::max(state.held_blend < target ? tuning.drift_onset
                                                     : std::abs(tuning.drift_release),
                           0.001f));
        move_towards(state.held_blend, target, static_cast<float>(static_cast<double>(dt) * rate));
    }
    state.drift = std::max(state.button_blend, state.held_blend);
    move_towards(state.peak_drift, 0.0f, dt);
    state.peak_drift = std::max(state.peak_drift, state.drift);
}

DriveImpulse tick_drive(float mass,
                        float gear_torque,
                        float speed,
                        float player_offset,
                        float player_boost,
                        int contact_count,
                        bool full_forward,
                        const Vec3& forward,
                        const Vec3& normal,
                        float dt) {
    const Vec3 direction =
        full_forward ? forward
                     : track_sub(forward, track_scale(normal, original_dot(normal, forward)));
    DriveImpulse result{
        static_cast<float>(static_cast<double>(mass) * gear_torque),
        speed,
        direction,
        Vec3{},
        false,
    };
    const float extra = static_cast<float>(static_cast<double>(player_offset) + player_boost);
    if (extra == 0.0f || contact_count <= 0) {
        return result;
    }
    const float along = original_dot(forward, direction);
    float amount = static_cast<float>(static_cast<double>(dt) * extra);
    if (extra < 0.0f && static_cast<float>(static_cast<double>(amount) * along + speed) < 0.0f &&
        std::abs(along) > 0.001f) {
        amount = std::min(0.0f, static_cast<float>(-static_cast<double>(speed) / along));
    }
    result.impulse = track_scale(track_scale(direction, amount), mass);
    result.applied = true;
    return result;
}

SkidState compute_skid_state(float lateral_total,
                             float speed,
                             float pedal,
                             float drift,
                             int contacts,
                             int gear) {
    SkidState out;
    out.smoke = std::clamp(
        static_cast<float>((static_cast<double>(lateral_total) - 1.0) / (12.5 - 1.0)),
        0.0f,
        1.0f);
    if (contacts > 0) {
        const bool forward = speed >= -0.25f;
        if (forward ? (pedal > 0.9f) : (pedal < -0.9f)) {
            const float ratio = std::clamp(speed / (forward ? 10.0f : -10.0f), 0.0f, 1.0f);
            out.burnout =
                static_cast<float>(1.0 - static_cast<float>(static_cast<double>(ratio) * ratio));
        } else if (forward ? (pedal < -0.9f) : (pedal > 0.9f)) {
            out.braking = 1.0f;
        }
        if (drift > 0.5f && std::abs(speed) > 13.411199569702148) {
            out.braking = 1.0f;
        }
    }
    if (gear == 0) {
        out.burnout = 0.0f;
    }
    return out;
}

SkidForce compute_skid_speedup(float mass,
                               float coefficient,
                               float lateral_speed,
                               int contacts,
                               const Vec3& right,
                               const Vec3& response,
                               const Vec3& velocity,
                               const Vec3& forward,
                               const Vec3& boost_direction) {
    if (contacts < 2) {
        return SkidForce{};
    }
    float opposing = original_dot(response, right);
    opposing = (static_cast<double>(lateral_speed) * opposing > 0.0) ? 0.0f : std::abs(opposing);
    float acceleration = static_cast<float>(static_cast<double>(coefficient) * opposing);
    const float squared = static_cast<float>(
        static_cast<double>(velocity.x) * velocity.x +
        static_cast<double>(velocity.y) * velocity.y +
        static_cast<double>(velocity.z) * velocity.z);
    const Vec3 heading = (squared < 1.0f) ? forward : track_normalize(velocity);
    const float sideways = std::abs(original_dot(right, heading));
    const float threshold = static_cast<float>(std::sin(0.1745329350233078));
    const float blend = std::clamp(
        static_cast<float>((static_cast<double>(sideways) - threshold) / threshold),
        0.0f,
        1.0f);
    acceleration = std::min(static_cast<float>(static_cast<double>(blend) * acceleration), 60.0f);
    return SkidForce{
        track_scale(boost_direction, static_cast<float>(static_cast<double>(mass) * acceleration)),
        true,
    };
}

YawResult compute_yaw_damping(YawState& state, const YawInput& input) {
    YawResult out{input.angular_velocity, Vec3{}, false, false};
    const float blend = std::min(std::max(input.damping0, input.damping1), 1.0f);
    if (blend != 0.0f) {
        const float yaw_torque = original_dot(input.tire_torque, input.up);
        out.torque = track_scale(
            input.up, static_cast<float>(static_cast<double>(0.0f - yaw_torque) * blend));
        out.apply_torque = true;
    }
    state.steering_bias = 0.0f;
    if (static_cast<double>(input.lateral_acceleration) * state.response_latch < 0.0 &&
        input.drift < 0.5f) {
        state.response_latch = 0.0f;
    }
    move_towards(state.response_latch, 0.0f, input.dt);
    if (input.contacts > 0 &&
        static_cast<double>(input.lateral_speed) * input.lateral_acceleration < -1.0 &&
        std::abs(input.lateral_speed) > 4.0f) {
        state.response_latch = (input.lateral_acceleration < 0.0f ? -1.0f : 1.0f) * 0.3f;
    }
    if (input.travel < 0.001f) {
        return out;
    }
    float damping = static_cast<float>(static_cast<double>(input.damping0) * 7.0 + 1.0);
    const float yaw = original_dot(input.angular_velocity, input.up);
    if (std::abs(yaw) > 6.0f) {
        damping = 2.0f;
    }
    if (input.angle_limit2 != 0.0f && input.angle_limit3 != 0.0f) {
        const float lane_blend = std::clamp(input.lanes - 2.0f, 0.0f, 1.0f);
        const float limit = static_cast<float>(
            static_cast<double>(static_cast<float>(
                (static_cast<double>(input.angle_limit3) - input.angle_limit2) * lane_blend +
                input.angle_limit2)) *
            0.017453293005625408);
        const float side = original_dot(input.right, input.track_right);
        float angle =
            0.0f - static_cast<float>(std::asin(static_cast<double>(std::clamp(side, -1.0f, 1.0f))));
        angle = std::abs(static_cast<float>(static_cast<double>(yaw) * 0.10000000149011612 + angle));
        const float excess = std::clamp(
            static_cast<float>((static_cast<double>(angle) - limit) / 0.2617993950843811),
            0.0f,
            1.0f);
        const float sign = (side < 0.0f) ? -1.0f : ((side > 0.0f) ? 1.0f : 0.0f);
        state.steering_bias = static_cast<float>(static_cast<double>(sign) * excess);
        damping = static_cast<float>(
            static_cast<double>(std::abs(state.steering_bias)) * 2.0 + damping);
    }
    const Vec3 perpendicular = track_sub(
        input.angular_velocity,
        track_scale(input.up, original_dot(input.up, input.angular_velocity)));
    out.angular_velocity = track_add(
        input.angular_velocity,
        track_scale(track_sub(perpendicular, input.angular_velocity),
                    static_cast<float>(static_cast<double>(input.dt) * damping)));
    out.apply_angular_velocity = true;
    return out;
}

bool apply_pace_result(RigidBodyState& body, const PaceResult& result) {
    if (!result.apply_velocity) {
        return false;
    }
    set_linear_velocity(body, result.velocity);
    return true;
}

bool apply_skid_force(RigidBodyState& body, const SkidForce& skid) {
    if (!skid.applied) {
        return false;
    }
    apply_force_at_position(body, skid.force, Vec3{});
    return true;
}

bool apply_yaw_result(RigidBodyState& body, const YawResult& yaw) {
    if (yaw.apply_torque) {
        apply_torque(body, yaw.torque);
    }
    if (yaw.apply_angular_velocity) {
        set_angular_velocity(body, yaw.angular_velocity);
    }
    return yaw.apply_torque || yaw.apply_angular_velocity;
}

} // namespace rr::recovered::vehicle
