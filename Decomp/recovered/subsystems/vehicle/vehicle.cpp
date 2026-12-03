#include "vehicle.hpp"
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

} // namespace rr::recovered::vehicle
