#include "vehicle.hpp"
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iostream>

using namespace rr::recovered;
using namespace rr::recovered::vehicle;

namespace {

bool approx_equal(float a, float b, float eps = 1e-6f) {
    return std::fabs(a - b) <= eps;
}

bool vec_approx_equal(const Vec3& a, const Vec3& b, float eps = 1e-6f) {
    return approx_equal(a.x, b.x, eps) && approx_equal(a.y, b.y, eps) &&
           approx_equal(a.z, b.z, eps);
}

bool vec_bit_equal(const Vec3& a, const Vec3& b) {
    auto bits = [](float v) {
        std::uint32_t out = 0;
        std::memcpy(&out, &v, sizeof(out));
        return out;
    };
    return bits(a.x) == bits(b.x) && bits(a.y) == bits(b.y) && bits(a.z) == bits(b.z);
}

void test_activation_and_flags_matrix() {
    const int states[] = {
        kActivationActive,
        kActivationIslandSleeping,
        kActivationDisableDeactivation,
        kActivationDisableSimulation,
    };
    const std::uint32_t flag_combos[] = {0u, 1u, 2u, 3u};

    for (std::uint32_t flags : flag_combos) {
        for (int state : states) {
            const bool blocked = (flags & kStaticOrKinematicFlags) != 0u;
            const int expected_state =
                blocked ? state
                        : ((state == kActivationDisableDeactivation ||
                            state == kActivationDisableSimulation)
                               ? state
                               : kActivationActive);
            const float expected_timer = blocked ? 3.0f : 0.0f;

            // 1. set_linear_velocity wake semantics (even on unchanged velocity)
            {
                RigidBodyState body;
                body.collision_flags = flags;
                body.activation_state = state;
                body.deactivation_timer = 3.0f;
                body.linear_velocity = Vec3{4.0f, -1.0f, 12.0f};

                set_linear_velocity(body, Vec3{4.0f, -1.0f, 12.0f});
                assert(body.activation_state == expected_state);
                assert(body.deactivation_timer == expected_timer);
                assert(vec_bit_equal(get_linear_velocity(body), Vec3{4.0f, -1.0f, 12.0f}));
            }

            // 2. set_angular_velocity wake semantics (even on unchanged velocity)
            {
                RigidBodyState body;
                body.collision_flags = flags;
                body.activation_state = state;
                body.deactivation_timer = 3.0f;
                body.angular_velocity = Vec3{0.5f, -2.0f, 0.25f};

                set_angular_velocity(body, Vec3{0.5f, -2.0f, 0.25f});
                assert(body.activation_state == expected_state);
                assert(body.deactivation_timer == expected_timer);
                assert(vec_bit_equal(get_angular_velocity(body), Vec3{0.5f, -2.0f, 0.25f}));
            }

            // 3. apply_force_at_position wake semantics (even for zero force)
            {
                RigidBodyState body;
                body.collision_flags = flags;
                body.activation_state = state;
                body.deactivation_timer = 3.0f;
                body.total_force = Vec3{1.0f, -2.0f, 3.0f};
                body.total_torque = Vec3{-4.0f, 5.0f, -6.0f};

                apply_force_at_position(body, Vec3{0.0f, 0.0f, 0.0f}, Vec3{1.2f, -0.3f, 2.4f});
                assert(body.activation_state == expected_state);
                assert(body.deactivation_timer == expected_timer);
                assert(vec_bit_equal(get_total_force(body), Vec3{1.0f, -2.0f, 3.0f}));
                assert(vec_bit_equal(get_total_torque(body), Vec3{-4.0f, 5.0f, -6.0f}));
            }

            // 4. apply_torque MUST NOT wake the body or clear deactivation_timer
            {
                RigidBodyState body;
                body.collision_flags = flags;
                body.activation_state = state;
                body.deactivation_timer = 3.0f;
                body.angular_factor = Vec3{0.8f, 0.4f, 1.0f};
                body.total_torque = Vec3{-4.0f, 5.0f, -6.0f};

                apply_torque(body, Vec3{13.7f, 2.9f, -7.1f});
                assert(body.activation_state == state);
                assert(body.deactivation_timer == 3.0f);
                const Vec3 expected_torque{
                    -4.0f + 0.8f * 13.7f,
                    5.0f + 0.4f * 2.9f,
                    -6.0f + 1.0f * -7.1f,
                };
                assert(vec_bit_equal(get_total_torque(body), expected_torque));
            }
        }
    }
}

void test_velocity_accessors_and_view() {
    RigidBodyState body;
    body.activation_state = kActivationIslandSleeping;
    body.deactivation_timer = 2.5f;

    set_linear_velocity(body, Vec3{1.5f, 2.5f, -3.5f});
    set_angular_velocity(body, Vec3{-0.25f, 0.75f, 1.25f});

    const RigidBodyView view = to_view(body);
    assert(vec_bit_equal(view.linear_velocity, Vec3{1.5f, 2.5f, -3.5f}));
    assert(vec_bit_equal(view.angular_velocity, Vec3{-0.25f, 0.75f, 1.25f}));
    assert(view.activation_state == kActivationActive);
    assert(view.deactivation_timer == 0.0f);
}

void test_off_center_force_and_conversions() {
    RigidBodyState body;
    body.inverse_mass = 0.25f;
    body.linear_factor = Vec3{1.0f, 0.3f, 0.7f};
    body.angular_factor = Vec3{0.8f, 0.4f, 1.0f};
    body.inverse_inertia_world = {{
        Vec3{0.2f, 0.03f, -0.04f},
        Vec3{0.03f, 0.3f, 0.02f},
        Vec3{-0.04f, 0.02f, 0.4f},
    }};
    body.total_force = Vec3{1.0f, -2.0f, 3.0f};
    body.total_torque = Vec3{-4.0f, 5.0f, -6.0f};

    const Vec3 force{13.7f, 2.9f, -7.1f};
    const Vec3 rel_pos{1.2f, -0.3f, 2.4f};
    apply_force_at_position(body, force, rel_pos);

    const float sx = 1.0f * 13.7f;
    const float sy = 0.3f * 2.9f;
    const float sz = 0.7f * -7.1f;
    const Vec3 expected_force{sx + 1.0f, sy + -2.0f, sz + 3.0f};

    const float cx = rel_pos.y * sz - rel_pos.z * sy;
    const float cy = rel_pos.z * sx - rel_pos.x * sz;
    const float cz = rel_pos.x * sy - rel_pos.y * sx;
    const Vec3 expected_torque{
        -4.0f + cx * 0.8f,
        cy * 0.4f + 5.0f,
        cz * 1.0f + -6.0f,
    };

    assert(vec_bit_equal(get_total_force(body), expected_force));
    assert(vec_bit_equal(get_total_torque(body), expected_torque));

    // Masked linear axis (y = 0) and masked angular axis (x = 0)
    body.linear_factor = Vec3{1.0f, 0.0f, 0.7f};
    body.angular_factor = Vec3{0.0f, 0.4f, 1.0f};

    const Vec3 lin_accel = convert_linear_impulse_to_accel(body, force);
    const Vec3 expected_lin_accel{
        (1.0f * force.x) * 0.25f,
        (0.0f * force.y) * 0.25f,
        (0.7f * force.z) * 0.25f,
    };
    assert(vec_bit_equal(lin_accel, expected_lin_accel));

    const Vec3 ang_accel = convert_torque_impulse_to_ang_accel(body, force);
    const Vec3 expected_ang_accel{
        0.0f * ((0.03f * force.y + 0.2f * force.x) + -0.04f * force.z),
        0.4f * ((0.3f * force.y + 0.03f * force.x) + 0.02f * force.z),
        1.0f * ((0.02f * force.y + -0.04f * force.x) + 0.4f * force.z),
    };
    assert(vec_bit_equal(ang_accel, expected_ang_accel));

    // Zero inverse mass zeroes linear acceleration (numerical 0, signed-zero permitted by SSE mulss)
    body.inverse_mass = 0.0f;
    assert(vec_approx_equal(convert_linear_impulse_to_accel(body, force), Vec3{0.0f, 0.0f, 0.0f}, 0.0f));
}

void test_steered_wheel_frame_and_contact_integration() {
    // 1. Identity body frame with zero steer -> unchanged axes
    Matrix3x4 identity{};
    identity.values[0] = 1.0f;
    identity.values[4] = 1.0f;
    identity.values[8] = 1.0f;

    const WheelFrame unsteered = compute_steered_wheel_frame(identity, 0.0f);
    assert(vec_bit_equal(unsteered.right, Vec3{1.0f, 0.0f, 0.0f}));
    assert(vec_bit_equal(unsteered.up, Vec3{0.0f, 1.0f, 0.0f}));
    assert(vec_bit_equal(unsteered.forward, Vec3{0.0f, 0.0f, 1.0f}));

    // 2. Positive steer (+0.35 rad) rotates forward toward +right and right toward -forward
    const float steer = 0.35f;
    const WheelFrame steered = compute_steered_wheel_frame(identity, steer);
    const float s = static_cast<float>(std::sin(static_cast<double>(steer)));
    const float c = static_cast<float>(std::cos(static_cast<double>(steer)));
    assert(vec_approx_equal(steered.right, Vec3{c, 0.0f, -s}));
    assert(vec_bit_equal(steered.up, Vec3{0.0f, 1.0f, 0.0f}));
    assert(vec_approx_equal(steered.forward, Vec3{s, 0.0f, c}));

    // 3. Banked body frame (3-4-5 right/up tilt in XY plane) preserves orthonormality
    Matrix3x4 banked{};
    banked.values[0] = 0.8f;
    banked.values[1] = 0.6f;
    banked.values[2] = 0.0f;
    banked.values[3] = -0.6f;
    banked.values[4] = 0.8f;
    banked.values[5] = 0.0f;
    banked.values[6] = 0.0f;
    banked.values[7] = 0.0f;
    banked.values[8] = 1.0f;

    const WheelFrame banked_steered = compute_steered_wheel_frame(banked, -0.5f);
    const float sn = static_cast<float>(std::sin(-0.5));
    const float cn = static_cast<float>(std::cos(-0.5));
    assert(vec_approx_equal(banked_steered.right, Vec3{cn * 0.8f, cn * 0.6f, -sn}));
    assert(vec_bit_equal(banked_steered.up, Vec3{-0.6f, 0.8f, 0.0f}));
    assert(vec_approx_equal(banked_steered.forward, Vec3{sn * 0.8f, sn * 0.6f, cn}));

    // 4. WheelContact integration: airborne contact does nothing and does not wake
    RigidBodyState body;
    body.inverse_mass = 0.001f;
    body.inverse_inertia_world = {{
        Vec3{0.002f, 0.0f, 0.0f},
        Vec3{0.0f, 0.001f, 0.0f},
        Vec3{0.0f, 0.0f, 0.003f},
    }};
    body.activation_state = kActivationIslandSleeping;
    body.deactivation_timer = 1.75f;

    WheelContact airborne;
    airborne.contact_point = Vec3{10.0f, 0.0f, 20.0f};
    airborne.in_contact = false;
    const Vec3 body_pos{10.0f, 0.5f, 18.0f};
    const Vec3 wheel_force{150.0f, 4000.0f, 1200.0f};

    assert(!apply_wheel_contact_force(body, airborne, wheel_force, body_pos));
    assert(body.activation_state == kActivationIslandSleeping);
    assert(body.deactivation_timer == 1.75f);
    assert(vec_bit_equal(get_total_force(body), Vec3{0.0f, 0.0f, 0.0f}));

    // 5. Grounded wheel contact wakes body, accumulates force & off-center torque, and integrates dv/dw
    WheelContact grounded;
    grounded.contact_point = Vec3{11.25f, 0.25f, 20.5f}; // rel_pos = (1.25, -0.25, 2.5)
    grounded.contact_normal = Vec3{0.0f, 1.0f, 0.0f};
    grounded.suspension_length = 0.25f;
    grounded.in_contact = true;
    grounded.surface_type = 1;

    assert(apply_wheel_contact_force(body, grounded, wheel_force, body_pos));
    assert(body.activation_state == kActivationActive);
    assert(body.deactivation_timer == 0.0f);
    assert(vec_bit_equal(get_total_force(body), wheel_force));

    assert(vec_bit_equal(get_total_torque(body), Vec3{-10300.0f, -1125.0f, 5037.5f}));

    const float dt = 1.0f / 60.0f;
    const Vec3 dv = convert_linear_impulse_to_accel(
        body, Vec3{body.total_force.x * dt, body.total_force.y * dt, body.total_force.z * dt});
    const Vec3 dw = convert_torque_impulse_to_ang_accel(
        body, Vec3{body.total_torque.x * dt, body.total_torque.y * dt, body.total_torque.z * dt});

    set_linear_velocity(body, Vec3{body.linear_velocity.x + dv.x,
                                   body.linear_velocity.y + dv.y,
                                   body.linear_velocity.z + dv.z});
    set_angular_velocity(body, Vec3{body.angular_velocity.x + dw.x,
                                    body.angular_velocity.y + dw.y,
                                    body.angular_velocity.z + dw.z});

    assert(vec_approx_equal(get_linear_velocity(body),
                            Vec3{150.0f * 0.001f * dt, 4000.0f * 0.001f * dt, 1200.0f * 0.001f * dt}));
    assert(vec_approx_equal(get_angular_velocity(body),
                            Vec3{-10300.0f * 0.002f * dt, -1125.0f * 0.001f * dt, 5037.5f * 0.003f * dt},
                            1e-4f));
}

void test_spring_and_matching_friction() {
    // Table nodes, interpolation, lower extrapolation, and upper extrapolation
    assert(approx_equal(matching_friction(10.0f), 6.0f, 0.0f));
    assert(approx_equal(matching_friction(20.0f), 8.0f, 0.0f));
    assert(approx_equal(matching_friction(15.0f), 7.0f, 0.0f));
    assert(approx_equal(matching_friction(0.0f), 4.0f, 0.0f));
    assert(approx_equal(matching_friction(160.0f), 21.5f, 0.0f));
    assert(approx_equal(matching_friction(290.0f), 28.0f, 0.0f));
    assert(approx_equal(matching_friction(300.0f), 28.5f, 0.0f));
    assert(approx_equal(matching_friction(440.0f), 35.5f, 0.0f));

    // Multi-step Spring::tick with matched friction
    Spring spring;
    spring.stiffness = 100.0f;
    spring.friction = matching_friction(spring.stiffness); // index 9 -> 17.5
    assert(approx_equal(spring.friction, 17.5f, 0.0f));

    const float dt = 1.0f / 60.0f;
    const float p1 = spring.tick(1.0f, dt);
    const float expected_v1 = 100.0f * dt;
    const float expected_p1 = expected_v1 * dt;
    assert(approx_equal(spring.velocity, expected_v1, 1e-6f));
    assert(approx_equal(p1, expected_p1, 1e-6f));

    const float p2 = spring.tick(1.0f, dt);
    assert(p2 > p1);
}

void test_handling_helpers() {
    // 1. compute_steer_limit & compute_steering_angle
    const SteeringParams sp{30.0f, 6.0f, 10.0f};
    const float limit_slow = compute_steer_limit(sp, 5.0f, 0.0f, 1.0f, 0.0f);
    assert(approx_equal(limit_slow, static_cast<float>(30.0 * 0.017453293005625408)));

    const float limit_fast = compute_steer_limit(sp, 44.704f, 0.0f, 1.0f, 0.0f); // 100 mph
    assert(approx_equal(limit_fast, static_cast<float>(6.0 * 0.017453293005625408)));

    const float limit_drift = compute_steer_limit(sp, 44.704f, 1.0f, 1.0f, 0.0f);
    assert(approx_equal(limit_drift, static_cast<float>(16.0 * 0.017453293005625408)));

    const float limit_counter = compute_steer_limit(sp, 44.704f, 1.0f, -1.0f, 0.5f);
    assert(approx_equal(limit_counter, static_cast<float>(8.0 * 0.017453293005625408)));

    // Low-speed heading fallback: lengthSquared < 1 uses forward so relative angle is 0
    const float angle_low_speed = compute_steering_angle(
        sp, 45.0f, 0.5f, 0.0f, 0.0f, 1.0f, 0.0f, Vec3{0.1f, 0.0f, 0.2f}, Vec3{0.0f, 0.0f, 1.0f});
    assert(approx_equal(angle_low_speed, limit_slow));

    // Velocity yawed right (+x, +z) gives positive relative angle clamped between [limit, wide]
    const float angle_yawed = compute_steering_angle(
        sp, 45.0f, 30.0f, 0.0f, 0.0f, 1.0f, 0.0f, Vec3{10.0f, 0.0f, 10.0f}, Vec3{0.0f, 0.0f, 1.0f});
    const float wide45 = static_cast<float>(45.0 * 0.017453293005625408);
    assert(approx_equal(angle_yawed, wide45, 1e-5f));

    // Negative input targets left bound
    const float angle_left = compute_steering_angle(
        sp, 45.0f, 5.0f, 0.0f, 0.0f, -0.5f, 0.0f, Vec3{0.0f, 0.0f, 10.0f}, Vec3{0.0f, 0.0f, 1.0f});
    assert(approx_equal(angle_left, -0.5f * limit_slow));

    // 2. compute_grip
    assert(approx_equal(compute_grip(20.0f, 0.0f), 1.0f, 0.0f));
    assert(approx_equal(compute_grip(0.0f, 40.0f), 0.0f, 0.0f));
    assert(approx_equal(compute_grip(20.0f, 40.0f), 0.75f, 0.0f));
    assert(approx_equal(compute_grip(160.0f, 40.0f), 0.75f, 0.0f)); // 180 - 160 = 20
    assert(approx_equal(compute_grip(60.0f, 40.0f), 1.0f, 0.0f));

    // 3. compute_lateral_friction & compute_forward_friction
    FrictionParams fp;
    fp.grip = 2.0f;
    fp.slip_cone = 30.0f;
    fp.dirt = 0.8f;
    fp.sand = 0.6f;
    fp.grass = 0.7f;
    fp.tarmac = 1.0f;
    fp.ice = 0.4f;
    fp.wet = 0.9f;
    fp.drift2 = 0.5f;
    fp.drift3 = 0.7f;
    fp.braking = 1.2f;
    fp.lift_off = 1.1f;
    fp.drift_slow = 4.0f;
    fp.brake_slow = 12.0f;
    fp.sand_slow = 3.0f;

    assert(approx_equal(compute_lateral_friction(fp, kSurfaceTarmac, 1.0f, 0.0f, 0.0f, 0.0f, 3.0f), 2.0f));
    assert(approx_equal(compute_lateral_friction(fp, kSurfaceDirt, 1.0f, 0.0f, 0.0f, 0.0f, 3.0f), 1.6f));
    assert(approx_equal(compute_lateral_friction(fp, kSurfaceSand, 1.0f, 0.0f, 0.0f, 0.0f, 3.0f), 1.2f));
    assert(approx_equal(compute_lateral_friction(fp, kSurfaceWet, 1.0f, 0.0f, 0.0f, 0.0f, 3.0f), 1.8f));
    assert(approx_equal(compute_lateral_friction(fp, kSurfaceIce, 1.0f, 0.0f, 0.0f, 0.0f, 3.0f), 0.8f));
    assert(approx_equal(compute_lateral_friction(fp, kSurfaceGrass, 1.0f, 0.0f, 0.0f, 0.0f, 3.0f), 1.4f));

    // Lift-off + 2.5 lanes drift + half brake
    const float lat_complex = compute_lateral_friction(fp, kSurfaceTarmac, 0.0f, 1.0f, 0.5f, 0.5f, 2.5f);
    // factor after lift_off=1.1, drift=0.5, driftGrip=0.6 -> 1.05 -> 0.5*(0.6-1.05)+1.05 = 0.825
    // brake=0.5 -> 0.5*(1.2-0.825)+0.825 = 1.0125; * 2.0 = 2.025
    assert(approx_equal(lat_complex, 2.025f, 1e-5f));

    // Forward friction: unparked vs parked
    const float fwd_moving = compute_forward_friction(fp, false, -20.0f, 0.5f, 0.25f, 2, Vec3{});
    // slow = 12*0.25 + 4*0.5 = 5.0; ground = 2*3.0 = 6.0; 20 * 6.0 * 0.25 + 5.0 = 35.0
    assert(approx_equal(fwd_moving, 35.0f));
    const float fwd_parked = compute_forward_friction(fp, true, 0.0f, 0.0f, 0.0f, 0, Vec3{3.0f, 4.0f, 0.0f});
    // xy = 5/10 = 0.5; (12 - 100) * 0.5 + 100 = 56.0
    assert(approx_equal(fwd_parked, 56.0f));

    // 4. should_stick_to_track
    assert(should_stick_to_track(0u, false, false));
    assert(!should_stick_to_track(0u, false, true));
    assert(!should_stick_to_track(0u, true, false));
    assert(should_stick_to_track(kNodeFlagForceStick, true, true));
    assert(!should_stick_to_track(kNodeFlagForceStick | kNodeFlagReleaseStick, false, false));
}

void test_suspension() {
    assert(approx_equal(suspension_gradient_cosine(),
                        static_cast<float>(std::cos(0.6981317400932312)),
                        0.0f));

    SuspensionInput in;
    in.dt = 1.0f / 60.0f;
    in.mass = 1200.0f;
    in.stiffness = 40.0f;
    in.damping = 4.0f;
    in.smoothing = 10.0f;
    in.compression = 0.25f;
    in.wheel_extent = 0.4f;
    in.stick = false;
    in.body_up = Vec3{0.0f, 1.0f, 0.0f};
    in.road_up = Vec3{0.0f, 1.0f, 0.0f};
    in.contact_normal = Vec3{0.0f, 1.0f, 0.0f};
    in.world_point = Vec3{1.0f, 0.0f, 2.0f};
    in.velocity = Vec3{2.0f, 1.0f, 10.0f};
    in.angular_velocity = Vec3{0.0f, 0.5f, 0.0f};

    const SuspensionResult r1 = compute_wheel_suspension(in, 4.0f);
    // angular x world = (0, 0.5, 0) x (1, 0, 2) = (1.0, 0.0, -0.5)
    assert(vec_approx_equal(r1.point_velocity, Vec3{3.0f, 1.0f, 9.5f}));
    assert(approx_equal(r1.travel, 0.25f));
    assert(approx_equal(r1.positive_load, 10.0f));
    // smooth = (10/60) * (10 - 4) + 4 = 5.0
    assert(approx_equal(r1.smoothed_load, 5.0f, 1e-5f));
    // damped load = 10 - 4 * 1 = 6; force.y = 1200 * 6 = 7200
    assert(vec_approx_equal(r1.force, Vec3{0.0f, 7200.0f, 0.0f}, 1e-3f));

    // Steep normal (> 40 deg from road_up) is replaced with road_up
    SuspensionInput steep = in;
    steep.contact_normal = Vec3{0.8f, 0.6f, 0.0f}; // cos(theta)=0.6 < cos(40 deg) ~ 0.766
    const SuspensionResult r_steep = compute_wheel_suspension(steep, 0.0f);
    assert(vec_bit_equal(r_steep.normal, in.road_up));

    // Stick adhesion cutoff vs non-stick negative compression
    SuspensionInput neg = in;
    neg.compression = -0.1f;
    neg.stick = false;
    assert(compute_wheel_suspension(neg, 0.0f).travel == 0.0f);
    assert(vec_bit_equal(compute_wheel_suspension(neg, 0.0f).force, Vec3{0.0f, 0.0f, 0.0f}));

    neg.stick = true; // cutoff = 0.001 - 0.2 = -0.199 -> -0.1 > -0.199 keeps negative travel
    const SuspensionResult r_stick = compute_wheel_suspension(neg, 0.0f);
    assert(approx_equal(r_stick.travel, -0.1f));
    assert(r_stick.positive_load == 0.0f);
    assert(r_stick.force.y < 0.0f);
}

void test_drive_weights_and_tire_forces() {
    // 1. Drive weight allocation
    const std::array<float, 4> comp{0.2f, 0.2f, 0.2f, 0.0f};
    const std::array<float, 4> ext{0.4f, 0.4f, 0.4f, 0.4f};
    const std::array<Vec3, 4> normals{
        Vec3{0.0f, 1.0f, 0.0f},
        Vec3{0.0f, -1.0f, 0.0f}, // opposite-facing normal -> 0
        Vec3{0.0f, 1.0f, 0.0f},
        Vec3{0.0f, 1.0f, 0.0f}, // compression == 0 with stick=false -> 0
    };
    const WheelDriveWeights dw = compute_wheel_drive_weights(
        0.7f, comp, ext, false, Vec3{0.0f, 1.0f, 0.0f}, normals);
    assert(approx_equal(dw.weights[0], 0.15f));
    assert(dw.weights[1] == 0.0f);
    assert(approx_equal(dw.weights[2], 0.35f));
    assert(dw.weights[3] == 0.0f);
    assert(approx_equal(dw.denominator, 0.5f)); // sum is 0.5 -> max(0.5, 0.5) = 0.5

    // Minimum denominator clamp at 0.5 when only one front wheel has weight 0.15
    const std::array<float, 4> single_comp{0.2f, 0.0f, 0.0f, 0.0f};
    const WheelDriveWeights dw_min = compute_wheel_drive_weights(
        0.7f, single_comp, ext, false, Vec3{0.0f, 1.0f, 0.0f}, normals);
    assert(approx_equal(dw_min.weights[0], 0.15f));
    assert(approx_equal(dw_min.denominator, 0.5f));

    // 2. Combined tire forces
    SuspensionInput susp_in;
    susp_in.dt = 1.0f / 60.0f;
    susp_in.mass = 1000.0f;
    susp_in.stiffness = 50.0f;
    susp_in.damping = 0.0f;
    susp_in.smoothing = 0.0f;
    susp_in.compression = 0.2f; // load = 10.0
    susp_in.wheel_extent = 0.4f;
    susp_in.body_up = Vec3{0.0f, 1.0f, 0.0f};
    susp_in.road_up = Vec3{0.0f, 1.0f, 0.0f};
    susp_in.contact_normal = Vec3{0.0f, 1.0f, 0.0f};
    susp_in.velocity = Vec3{4.0f, 0.0f, 20.0f};

    const SuspensionResult susp = compute_wheel_suspension(susp_in, 0.0f);
    TireInput tire_in;
    tire_in.base_lateral_friction = 20.0f;
    tire_in.slip_cone = 30.0f;
    tire_in.throttle = 1.0f;
    tire_in.equalisation = 0.5f;
    tire_in.grip_reduction = 0.0f;
    tire_in.contacts = 4;
    tire_in.override_load = 0.0f;
    tire_in.traction_timer = 1.0f;
    tire_in.traction_blend = 1.0f;
    tire_in.drive_force = 2000.0f;
    tire_in.drive_weight = 0.25f;
    tire_in.drive_denominator = 1.0f;
    tire_in.slope_aid = 0.0f;
    tire_in.right = Vec3{1.0f, 0.0f, 0.0f};
    tire_in.forward = Vec3{0.0f, 0.0f, 1.0f};
    tire_in.gravity = Vec3{0.0f, -1.0f, 0.0f};

    const TireResult tr = compute_wheel_tire_forces(susp_in, susp, tire_in);
    assert(approx_equal(tr.absolute_lateral_speed, 4.0f));
    assert(tr.force.x < 0.0f); // opposes positive +x velocity
    assert(approx_equal(tr.force.y, susp.force.y));
    assert(approx_equal(tr.force.z, 500.0f)); // 2000 * 0.25 / 1.0

    // Traction blend attenuation & 50-unit lateral cap
    TireInput capped = tire_in;
    capped.base_lateral_friction = 5000.0f;
    capped.traction_timer = 0.0f;
    capped.traction_blend = 0.0f; // scales 50.0 down to 50.0 * 0.0025 = 0.125
    susp_in.velocity = Vec3{100.0f, 0.0f, 20.0f};
    const SuspensionResult susp_fast = compute_wheel_suspension(susp_in, 0.0f);
    const TireResult tr_capped = compute_wheel_tire_forces(susp_in, susp_fast, capped);
    assert(approx_equal(tr_capped.force.x, -1000.0f * (50.0f * 0.0024999999441206455f), 1e-3f));
}

void test_apply_four_wheel_forces_pipeline() {
    // 1. All airborne: does not wake sleeping body or accumulate forces
    FourWheelStepInput step;
    step.dt = 1.0f / 60.0f;
    step.mass = 1200.0f;
    step.stiffness = 40.0f;
    step.damping = 4.0f;
    step.smoothing = 10.0f;
    step.stick = false;
    step.body_position = Vec3{0.0f, 1.0f, 0.0f};
    step.body_frame = WheelFrame{
        Vec3{1.0f, 0.0f, 0.0f},
        Vec3{0.0f, 1.0f, 0.0f},
        Vec3{0.0f, 0.0f, 1.0f},
    };
    step.road_up = Vec3{0.0f, 1.0f, 0.0f};
    step.gravity = Vec3{0.0f, -1.0f, 0.0f};
    step.steer_angle = 0.2f;
    step.rear_drive_bias = 0.6f;
    step.drive_force = 3000.0f;
    step.slip_cone = 25.0f;
    step.throttle = 1.0f;
    step.equalisation = 0.5f;

    const std::array<Vec3, 4> wheel_offsets{{
        Vec3{-0.8f, -0.5f, 1.4f},
        Vec3{0.8f, -0.5f, 1.4f},
        Vec3{-0.8f, -0.5f, -1.4f},
        Vec3{0.8f, -0.5f, -1.4f},
    }};
    for (std::size_t i = 0; i < 4; ++i) {
        step.wheels[i].contact.contact_point = Vec3{
            step.body_position.x + wheel_offsets[i].x,
            step.body_position.y + wheel_offsets[i].y,
            step.body_position.z + wheel_offsets[i].z,
        };
        step.wheels[i].contact.contact_normal = Vec3{0.0f, 1.0f, 0.0f};
        step.wheels[i].contact.in_contact = false;
        step.wheels[i].compression = 0.2f;
        step.wheels[i].wheel_extent = 0.4f;
        step.wheels[i].base_lateral_friction = 12.0f;
        step.wheels[i].world_point = wheel_offsets[i];
    }

    RigidBodyState body;
    body.inverse_mass = 1.0f / step.mass;
    body.activation_state = kActivationIslandSleeping;
    body.deactivation_timer = 2.0f;
    body.linear_velocity = Vec3{1.0f, 0.0f, 15.0f};
    body.angular_velocity = Vec3{0.0f, 0.1f, 0.0f};

    std::array<float, 4> prev_loads{};
    const FourWheelStepResult airborne_res = apply_four_wheel_forces(body, step, prev_loads);
    assert(airborne_res.contact_count == 0);
    assert(body.activation_state == kActivationIslandSleeping);
    assert(body.deactivation_timer == 2.0f);
    assert(vec_bit_equal(get_total_force(body), Vec3{0.0f, 0.0f, 0.0f}));
    assert(vec_bit_equal(get_total_torque(body), Vec3{0.0f, 0.0f, 0.0f}));

    // 2. All 4 wheels grounded: steered front frames, suspension + tire forces applied to RigidBodyState
    for (std::size_t i = 0; i < 4; ++i) {
        step.wheels[i].contact.in_contact = true;
    }

    const FourWheelStepResult grounded_res = apply_four_wheel_forces(body, step, prev_loads);
    assert(grounded_res.contact_count == 4);
    assert(approx_equal(grounded_res.drive_denominator, 1.0f));
    assert(body.activation_state == kActivationActive);
    assert(body.deactivation_timer == 0.0f);

    // Front wheels steered, rear wheels unsteered
    const WheelFrame expected_front = compute_steered_wheel_frame(step.body_frame, step.steer_angle);
    assert(vec_bit_equal(grounded_res.wheels[0].frame.forward, expected_front.forward));
    assert(vec_bit_equal(grounded_res.wheels[1].frame.right, expected_front.right));
    assert(vec_bit_equal(grounded_res.wheels[2].frame.forward, step.body_frame.forward));
    assert(vec_bit_equal(grounded_res.wheels[3].frame.right, step.body_frame.right));

    // Verify RigidBodyState force/torque match replaying apply_wheel_contact_force for the 4 wheel forces
    RigidBodyState expected_body;
    expected_body.inverse_mass = body.inverse_mass;
    double lat_travel_accum = 0.0;
    for (std::size_t i = 0; i < 4; ++i) {
        assert(grounded_res.wheels[i].applied);
        assert(approx_equal(prev_loads[i], grounded_res.wheels[i].suspension.smoothed_load, 0.0f));
        assert(apply_wheel_contact_force(
            expected_body, step.wheels[i].contact, grounded_res.wheels[i].tire.force, step.body_position));
        lat_travel_accum = static_cast<float>(
            static_cast<double>(grounded_res.wheels[i].tire.absolute_lateral_speed) *
                grounded_res.wheels[i].suspension.travel +
            lat_travel_accum);
    }
    assert(vec_bit_equal(get_total_force(body), get_total_force(expected_body)));
    assert(vec_bit_equal(get_total_torque(body), get_total_torque(expected_body)));
    assert(approx_equal(grounded_res.lateral_speed_travel_total, static_cast<float>(lat_travel_accum), 0.0f));

    // 3. Mixed contact (front-left and rear-right airborne): only grounded wheels contribute
    body.total_force = Vec3{};
    body.total_torque = Vec3{};
    step.wheels[0].contact.in_contact = false;
    step.wheels[3].contact.in_contact = false;
    const FourWheelStepResult mixed_res = apply_four_wheel_forces(body, step, prev_loads);
    assert(mixed_res.contact_count == 2);
    assert(!mixed_res.wheels[0].applied);
    assert(mixed_res.wheels[1].applied);
    assert(mixed_res.wheels[2].applied);
    assert(!mixed_res.wheels[3].applied);
    assert(mixed_res.wheels[0].drive_weight == 0.0f);
    assert(approx_equal(mixed_res.wheels[1].drive_weight, 0.2f)); // (1 - 0.6) * 0.5
    assert(approx_equal(mixed_res.wheels[2].drive_weight, 0.3f)); // 0.6 * 0.5
    assert(mixed_res.wheels[3].drive_weight == 0.0f);
    assert(approx_equal(mixed_res.drive_denominator, 0.5f));
}

} // namespace

int main() {
    test_activation_and_flags_matrix();
    test_velocity_accessors_and_view();
    test_off_center_force_and_conversions();
    test_steered_wheel_frame_and_contact_integration();
    test_spring_and_matching_friction();
    test_handling_helpers();
    test_suspension();
    test_drive_weights_and_tire_forces();
    test_apply_four_wheel_forces_pipeline();
    std::cout << "PASS: test-vehicle\n";
    return 0;
}
