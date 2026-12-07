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

void test_pedals_and_manual_offset() {
    // 1. auto_accel_brake: acceleration vs braking ranges, feed-forward, clamp, and ramp suppression
    const Pedals accel_unclamped = auto_accel_brake(30.0f, 20.0f, false, false);
    const float expected_feed = (20.0f / 44.704f) * 0.01f;
    const float expected_raw = static_cast<float>((30.0 - 20.0) / 1.34112f) + expected_feed;
    assert(approx_equal(accel_unclamped.accelerator, expected_raw, 1e-5f));
    assert(accel_unclamped.brake == 0.0f);

    const Pedals accel_clamped = auto_accel_brake(30.0f, 20.0f, true, false);
    assert(approx_equal(accel_clamped.accelerator, 1.0f, 0.0f));
    assert(accel_clamped.brake == 0.0f);

    const Pedals braking_active = auto_accel_brake(10.0f, 20.0f, true, false);
    assert(braking_active.accelerator == 0.0f);
    assert(approx_equal(braking_active.brake, 1.0f, 0.0f));

    const Pedals braking_partial = auto_accel_brake(18.0f, 20.0f, true, false);
    const float expected_partial =
        static_cast<float>(-2.0 / 4.4704f) + (20.0f / 44.704f) * 0.01f;
    assert(braking_partial.accelerator == 0.0f);
    assert(approx_equal(braking_partial.brake, -expected_partial, 1e-5f));

    // On ramp suppresses brake output while keeping accelerator logic unchanged
    const Pedals braking_on_ramp = auto_accel_brake(10.0f, 20.0f, true, true);
    assert(braking_on_ramp.accelerator == 0.0f);
    assert(braking_on_ramp.brake == 0.0f);

    // 2. manual_speed_offset
    assert(manual_speed_offset(true, 1.0f, 0.0f, 20.0f) == 0.0f);
    assert(approx_equal(manual_speed_offset(false, 1.5f, -1.0f, 20.0f), 24.0f)); // clamped accel=1, brake=0
    // Coasting (accel=0, brake=0): -0.1875 * 16 = -3.0
    assert(approx_equal(manual_speed_offset(false, 0.0f, 0.0f, 16.0f), -3.0f));
    // Lower limit prevents negative target speed: -8 - 0.1875*4 = -8.75, clamped to -pace_speed (-4.0)
    assert(approx_equal(manual_speed_offset(false, 0.0f, 1.0f, 4.0f), -4.0f));
}

void test_pace_target_speed_and_body_integration() {
    // 1. Inactive marker leaves velocity untouched
    PaceState state;
    state.spring.stiffness = 40.0f;
    state.spring.friction = matching_friction(40.0f);

    PaceInput in;
    in.dt = 1.0f / 60.0f;
    in.pace_speed = 25.0f;
    in.speed = 25.0f;
    in.distance_to_marker = 5.0f;
    in.desired_offset = 0.0f;
    in.vehicle_offset = 0.0f;
    in.top_speed = 50.0f;
    in.velocity = Vec3{0.0f, -2.0f, 30.0f};
    in.gravity_direction = Vec3{0.0f, -1.0f, 0.0f};
    in.marker_active = false;

    const PaceResult inactive_res = tick_target_speed(state, in);
    assert(!inactive_res.apply_velocity);
    assert(vec_bit_equal(inactive_res.velocity, in.velocity));

    // 2. Behind target (large negative error) lowers target_speed and scales 3D velocity
    in.marker_active = true;
    in.distance_to_marker = -4.0f; // error = 0 + (-4) - 0 - 0 - 1 = -5
    const PaceResult slowed = tick_target_speed(state, in);
    assert(approx_equal(state.spring.position, -5.0f, 0.05f));
    assert(state.target_speed < in.pace_speed);
    assert(slowed.apply_velocity);
    const float expected_scale = state.target_speed / 30.0f;
    assert(vec_approx_equal(slowed.velocity,
                            Vec3{0.0f, -2.0f * expected_scale, 30.0f * expected_scale},
                            1e-5f));

    // RigidBodyState integration: apply_pace_result wakes sleeping body only when apply_velocity=true
    RigidBodyState body;
    body.activation_state = kActivationIslandSleeping;
    body.deactivation_timer = 2.0f;
    body.linear_velocity = in.velocity;

    assert(!apply_pace_result(body, inactive_res));
    assert(body.activation_state == kActivationIslandSleeping);
    assert(body.deactivation_timer == 2.0f);
    assert(vec_bit_equal(get_linear_velocity(body), in.velocity));

    assert(apply_pace_result(body, slowed));
    assert(body.activation_state == kActivationActive);
    assert(body.deactivation_timer == 0.0f);
    assert(vec_bit_equal(get_linear_velocity(body), slowed.velocity));

    // 3. On ramp suppresses velocity clamping even when horizontal_speed > target_speed
    PaceInput ramp_in = in;
    ramp_in.on_ramp = true;
    const PaceResult ramp_res = tick_target_speed(state, ramp_in);
    assert(!ramp_res.apply_velocity);
    assert(vec_bit_equal(ramp_res.velocity, ramp_in.velocity));

    // 4. speed_override sets target_speed to horizontal_speed (gravity component subtracted)
    PaceInput override_in = in;
    override_in.speed_override = true;
    const PaceResult override_res = tick_target_speed(state, override_in);
    assert(!override_res.apply_velocity);
    assert(approx_equal(state.target_speed, 30.0f, 1e-5f));
}

void test_lane_count() {
    assert(approx_equal(compute_lane_count(false, 0.5f, 0.5f, 0.5f, 0.5f, 0.5f), 3.0f, 0.0f));
    assert(approx_equal(compute_lane_count(true, 1.0f, 1.0f, 1.0f, 1.0f, 0.4f), 3.0f, 0.0f));
    // left = (1.0 - 0.5)*0.25 + 0.5 = 0.625; right = (0.5 - 1.0)*0.25 + 1.0 = 0.875
    // 3 - (1 - 0.625) - (1 - 0.875) = 3 - 0.375 - 0.125 = 2.5
    assert(approx_equal(compute_lane_count(true, 0.5f, 1.0f, 1.0f, 0.5f, 0.25f), 2.5f, 1e-6f));
}

void test_vehicle_inputs() {
    InputTuning tuning;
    tuning.steer_onset = 0.2f;
    tuning.drift_delay = 0.1f;
    tuning.drift_onset = 0.25f;
    tuning.drift_release = -0.5f; // <= 0 enables latch behavior
    tuning.drift_hold = 0.3f;

    VehicleInputState s;
    s.steering = 0.6f;
    s.lateral_acceleration = 4.0f; // opposes latch=-1 (product = -4 <= -2, keeps latch alive)

    VehicleInput in;
    in.accelerator = 1.0f;
    in.brake = 0.25f;
    in.steer = 0.2f; // reversal/backoff relative to s.steering=0.6 -> snaps to 0.2
    in.auxiliary = 0.5f;
    in.drift_pressed = true;

    const Vec3 t0{0.0f, 0.0f, 1.0f};
    const Vec3 t1{1.0f, 0.0f, 0.0f};
    const Vec3 t2{0.0f, 1.0f, 0.0f}; // (t1 x t0) . t2 = (0, -1, 0) . (0, 1, 0) = -1 -> asin(-1) = -pi/2

    const float dt = 0.1f;
    tick_vehicle_inputs(s, in, tuning, dt, t0, t1, t2);
    assert(approx_equal(s.steering, 0.2f, 1e-6f));
    assert(approx_equal(s.auxiliary, 0.5f, 1e-6f)); // dt * 10 = 1.0 reaches 0.5
    // pedal target = 1.0 - 0.5 = 0.5; step = 0.1 * 6.6666665 = 0.6666666 -> reaches 0.5
    assert(approx_equal(s.pedal, 0.5f, 1e-6f));
    assert(approx_equal(s.track_angle, static_cast<float>(std::asin(-1.0)), 1e-6f));
    // button_blend moves 0 -> 0.4 (rate = 1/0.25 = 4, step = 0.4)
    assert(approx_equal(s.button_blend, 0.4f, 1e-6f));
    // latch triggered by drift_pressed with steer > 0 -> -1.0; held_blend -> 0.4
    assert(approx_equal(s.latch, -1.0f, 0.0f));
    assert(!s.exited);
    assert(approx_equal(s.held_blend, 0.4f, 1e-6f));
    assert(approx_equal(s.drift, 0.4f, 1e-6f));
    assert(approx_equal(s.peak_drift, 0.4f, 1e-6f));

    // Countersteer (steer = -0.5 -> latch * steer > 0) exits latch
    in.drift_pressed = false;
    in.steer = -0.5f;
    tick_vehicle_inputs(s, in, tuning, dt, t0, t1, t2);
    assert(s.latch == 0.0f);
    assert(s.exited);

    // Disabled input zeroes accel/brake/steer but keeps auxiliary
    in.disabled = true;
    in.accelerator = 0.9f;
    in.brake = 0.8f;
    in.steer = 0.7f;
    in.auxiliary = 0.6f;
    tick_vehicle_inputs(s, in, tuning, dt, t0, t1, t2);
    assert(in.accelerator == 0.0f);
    assert(in.brake == 0.0f);
    assert(in.steer == 0.0f);
    assert(approx_equal(in.auxiliary, 0.6f, 0.0f));
}

void test_tick_drive() {
    const Vec3 forward{0.0f, 0.0f, 1.0f};
    const Vec3 normal{0.0f, 0.8f, 0.6f};

    // 1. No extra offset or zero contacts -> no impulse applied, direction projected
    const DriveImpulse no_extra =
        tick_drive(1000.0f, 5.0f, 20.0f, 0.0f, 0.0f, 4, false, forward, normal, 1.0f / 60.0f);
    assert(approx_equal(no_extra.drive_force, 5000.0f));
    assert(approx_equal(no_extra.cached_speed, 20.0f));
    assert(!no_extra.applied);
    assert(vec_bit_equal(no_extra.impulse, Vec3{0.0f, 0.0f, 0.0f}));
    // forward - normal * dot(normal, forward) = (0, -0.48, 0.64)
    assert(vec_approx_equal(no_extra.direction, Vec3{0.0f, -0.48f, 0.64f}));

    const DriveImpulse airborne =
        tick_drive(1000.0f, 5.0f, 20.0f, 4.0f, 2.0f, 0, true, forward, normal, 1.0f / 60.0f);
    assert(!airborne.applied);
    assert(vec_bit_equal(airborne.direction, forward));

    // 2. Positive offset + boost applied on ground
    const DriveImpulse boost_drive =
        tick_drive(1000.0f, 5.0f, 10.0f, 3.0f, 6.0f, 2, true, forward, normal, 0.5f);
    assert(boost_drive.applied);
    // amount = 0.5 * 9.0 = 4.5; impulse = forward * 4.5 * 1000
    assert(vec_approx_equal(boost_drive.impulse, Vec3{0.0f, 0.0f, 4500.0f}));

    // 3. Negative offset clamped so speed does not reverse past zero
    const DriveImpulse clamped_brake =
        tick_drive(1000.0f, 2.0f, 2.0f, -10.0f, 0.0f, 4, true, forward, normal, 1.0f);
    assert(clamped_brake.applied);
    // amount clamped to -speed / 1.0 = -2.0 -> impulse.z = -2000
    assert(vec_approx_equal(clamped_brake.impulse, Vec3{0.0f, 0.0f, -2000.0f}));
}

void test_skid_state_and_speedup_integration() {
    // 1. compute_skid_state
    const SkidState burnout = compute_skid_state(12.5f, 5.0f, 0.95f, 0.0f, 4, 1);
    assert(approx_equal(burnout.smoke, 1.0f, 0.0f));
    assert(approx_equal(burnout.burnout, 0.75f, 1e-6f)); // 1 - 0.5^2
    assert(burnout.braking == 0.0f);

    // Neutral gear (gear == 0) suppresses burnout
    const SkidState neutral = compute_skid_state(12.5f, 5.0f, 0.95f, 0.0f, 4, 0);
    assert(neutral.burnout == 0.0f);

    // Reverse gear burnout vs braking
    const SkidState rev_burnout = compute_skid_state(1.0f, -5.0f, -0.95f, 0.0f, 2, -1);
    assert(rev_burnout.smoke == 0.0f);
    assert(approx_equal(rev_burnout.burnout, 0.75f, 1e-6f));
    assert(rev_burnout.braking == 0.0f);

    // High-speed drift sets braking skid
    const SkidState drift_skid = compute_skid_state(6.75f, 20.0f, 0.0f, 0.75f, 2, 3);
    assert(approx_equal(drift_skid.smoke, 0.5f, 1e-6f));
    assert(drift_skid.braking == 1.0f);

    // 2. compute_skid_speedup & apply_skid_force
    const Vec3 right{1.0f, 0.0f, 0.0f};
    const Vec3 forward{0.0f, 0.0f, 1.0f};
    const Vec3 boost_dir{0.0f, 0.0f, 1.0f};

    // Fewer than 2 contacts -> not applied
    const SkidForce single_wheel = compute_skid_speedup(
        1000.0f, 2.0f, 5.0f, 1, right, Vec3{-10.0f, 0.0f, 0.0f}, Vec3{10.0f, 0.0f, 10.0f},
        forward, boost_dir);
    assert(!single_wheel.applied);
    assert(vec_bit_equal(single_wheel.force, Vec3{0.0f, 0.0f, 0.0f}));

    // 2+ contacts with reinforcing response -> intentional zero-force call (applied = true)
    const SkidForce zero_call = compute_skid_speedup(
        1000.0f, 2.0f, 5.0f, 2, right, Vec3{10.0f, 0.0f, 0.0f}, Vec3{10.0f, 0.0f, 10.0f},
        forward, boost_dir);
    assert(zero_call.applied);
    assert(vec_bit_equal(zero_call.force, Vec3{0.0f, 0.0f, 0.0f}));

    // Opposing response and large sideways heading hits 60-unit acceleration cap
    const SkidForce capped_skid = compute_skid_speedup(
        1000.0f, 10.0f, 5.0f, 4, right, Vec3{-20.0f, 0.0f, 0.0f}, Vec3{10.0f, 0.0f, 10.0f},
        forward, boost_dir);
    assert(capped_skid.applied);
    assert(vec_approx_equal(capped_skid.force, Vec3{0.0f, 0.0f, 60000.0f}));

    // RigidBodyState integration: not applied leaves asleep; applied=true (even 0 force) wakes
    RigidBodyState body;
    body.activation_state = kActivationIslandSleeping;
    body.deactivation_timer = 3.0f;
    assert(!apply_skid_force(body, single_wheel));
    assert(body.activation_state == kActivationIslandSleeping);
    assert(body.deactivation_timer == 3.0f);

    assert(apply_skid_force(body, zero_call));
    assert(body.activation_state == kActivationActive);
    assert(body.deactivation_timer == 0.0f);
    assert(vec_bit_equal(get_total_force(body), Vec3{0.0f, 0.0f, 0.0f}));

    assert(apply_skid_force(body, capped_skid));
    assert(vec_approx_equal(get_total_force(body), capped_skid.force));
    assert(vec_bit_equal(get_total_torque(body), Vec3{0.0f, 0.0f, 0.0f})); // applied at body center
}

void test_yaw_damping_and_body_integration() {
    YawState state;
    YawInput in;
    in.dt = 1.0f / 60.0f;
    in.travel = 0.0f; // below 0.001 threshold -> skips angular velocity damping
    in.damping0 = 0.2f;
    in.damping1 = 0.5f;
    in.lateral_acceleration = -3.0f;
    in.lateral_speed = 5.0f;
    in.drift = 0.0f;
    in.contacts = 4;
    in.angle_limit2 = 15.0f;
    in.angle_limit3 = 30.0f;
    in.lanes = 2.5f;
    in.up = Vec3{0.0f, 1.0f, 0.0f};
    in.right = Vec3{1.0f, 0.0f, 0.0f};
    in.track_right = Vec3{0.7f, 0.0f, 0.7141428f}; // side = 0.7 -> asin(0.7) ~ 0.7754 rad
    in.angular_velocity = Vec3{0.2f, 2.0f, -0.1f};
    in.tire_torque = Vec3{10.0f, 40.0f, -5.0f};

    // 1. Low travel: cancels tire yaw torque (blend = 0.5 -> -20*up) without setting angular velocity
    const YawResult torque_only = compute_yaw_damping(state, in);
    assert(torque_only.apply_torque);
    assert(!torque_only.apply_angular_velocity);
    assert(vec_approx_equal(torque_only.torque, Vec3{0.0f, -20.0f, 0.0f}));
    assert(approx_equal(state.response_latch, -0.3f, 0.0f));
    assert(state.steering_bias == 0.0f);

    // RigidBodyState integration: torque-only MUST NOT wake sleeping body
    RigidBodyState body;
    body.activation_state = kActivationIslandSleeping;
    body.deactivation_timer = 4.0f;
    body.angular_factor = Vec3{1.0f, 0.5f, 1.0f};
    body.angular_velocity = in.angular_velocity;
    assert(apply_yaw_result(body, torque_only));
    assert(body.activation_state == kActivationIslandSleeping);
    assert(body.deactivation_timer == 4.0f);
    assert(vec_approx_equal(get_total_torque(body), Vec3{0.0f, -10.0f, 0.0f}));
    assert(vec_bit_equal(get_angular_velocity(body), in.angular_velocity));

    // 2. Active travel damps only the up-axis angular velocity and updates steering_bias
    in.travel = 0.1f;
    in.damping0 = 0.0f;
    in.damping1 = 0.0f;
    const YawResult ang_only = compute_yaw_damping(state, in);
    assert(!ang_only.apply_torque);
    assert(ang_only.apply_angular_velocity);
    assert(state.steering_bias > 0.0f);
    assert(vec_approx_equal(Vec3{ang_only.angular_velocity.x, 0.0f, ang_only.angular_velocity.z},
                            Vec3{0.2f, 0.0f, -0.1f}));
    assert(ang_only.angular_velocity.y < in.angular_velocity.y);

    // RigidBodyState integration: angular-velocity setter wakes sleeping body
    assert(apply_yaw_result(body, ang_only));
    assert(body.activation_state == kActivationActive);
    assert(body.deactivation_timer == 0.0f);
    assert(vec_bit_equal(get_angular_velocity(body), ang_only.angular_velocity));

    // 3. Even when angular_velocity is numerically unchanged (yaw == 0), apply_angular_velocity wakes
    in.angular_velocity = Vec3{0.3f, 0.0f, -0.4f};
    in.angle_limit2 = 0.0f;
    const YawResult unchanged_ang = compute_yaw_damping(state, in);
    assert(unchanged_ang.apply_angular_velocity);
    assert(vec_bit_equal(unchanged_ang.angular_velocity, in.angular_velocity));

    body.activation_state = kActivationIslandSleeping;
    body.deactivation_timer = 1.5f;
    body.angular_velocity = in.angular_velocity;
    assert(apply_yaw_result(body, unchanged_ang));
    assert(body.activation_state == kActivationActive);
    assert(body.deactivation_timer == 0.0f);
}

std::uint32_t float_bits(float v) {
    std::uint32_t bits = 0u;
    std::memcpy(&bits, &v, sizeof(bits));
    return bits;
}

float bits_to_float(std::uint32_t bits) {
    float v = 0.0f;
    std::memcpy(&v, &bits, sizeof(v));
    return v;
}

void test_vector3_and_matrix48_ref_constructors() {
    // source-384: construct_vector3_from_refs (VA 0x426f00)
    {
        PaddedVec3 dst;
        dst.x = 1.0f;
        dst.y = 2.0f;
        dst.z = 3.0f;
        dst.pad = bits_to_float(0x80000000u); // -0.0f

        const float snan = bits_to_float(0x7f800001u);
        const float neg_zero = bits_to_float(0x80000000u);
        const float val_c = -42.5f;
        assert(construct_vector3_from_refs(&dst, snan, neg_zero, val_c) == &dst);
        assert(float_bits(dst.x) == 0x7f800001u);
        assert(float_bits(dst.y) == 0x80000000u);
        assert(float_bits(dst.z) == float_bits(val_c));
        assert(float_bits(dst.pad) == 0u);

        // Sequential alias order: b aliases dst.x, c aliases dst.y.
        const float fresh = 7.25f;
        assert(construct_vector3_from_refs(&dst, fresh, dst.x, dst.y) == &dst);
        assert(float_bits(dst.x) == float_bits(fresh));
        assert(float_bits(dst.y) == float_bits(fresh));
        assert(float_bits(dst.z) == float_bits(fresh));
        assert(float_bits(dst.pad) == 0u);
    }

    // source-532: construct_matrix48_from_refs (VA 0x426f30)
    {
        Matrix48 m;
        for (int r = 0; r < 3; ++r) {
            for (int c = 0; c < 4; ++c) {
                m.rows[r][c] = bits_to_float(0xdeadbeefu);
            }
        }
        const float v[9] = {
            bits_to_float(0x7f800001u), // sNaN preserved verbatim
            bits_to_float(0x80000000u), // -0.0f preserved verbatim
            3.0f, 4.0f, 5.0f, 6.0f, 7.0f, 8.0f, 9.0f,
        };
        assert(construct_matrix48_from_refs(
                   &m, v[0], v[1], v[2], v[3], v[4], v[5], v[6], v[7], v[8]) == &m);
        assert(float_bits(m.rows[0][0]) == 0x7f800001u);
        assert(float_bits(m.rows[0][1]) == 0x80000000u);
        assert(float_bits(m.rows[0][2]) == float_bits(3.0f));
        assert(float_bits(m.rows[0][3]) == 0u);
        assert(float_bits(m.rows[1][0]) == float_bits(4.0f));
        assert(float_bits(m.rows[1][1]) == float_bits(5.0f));
        assert(float_bits(m.rows[1][2]) == float_bits(6.0f));
        assert(float_bits(m.rows[1][3]) == 0u);
        assert(float_bits(m.rows[2][0]) == float_bits(7.0f));
        assert(float_bits(m.rows[2][1]) == float_bits(8.0f));
        assert(float_bits(m.rows[2][2]) == float_bits(9.0f));
        assert(float_bits(m.rows[2][3]) == 0u);

        // Alias order: d reads m.rows[0][3] AFTER it is zeroed; e reads new m.rows[0][0];
        // g reads m.rows[1][3] AFTER it is zeroed.
        m.rows[0][3] = 99.0f;
        m.rows[1][3] = 88.0f;
        const float a = 11.0f;
        const float b = 22.0f;
        const float c = 33.0f;
        const float f = 44.0f;
        const float h = 55.0f;
        const float i = 66.0f;
        assert(construct_matrix48_from_refs(
                   &m, a, b, c, m.rows[0][3], m.rows[0][0], f, m.rows[1][3], h, i) == &m);
        assert(float_bits(m.rows[1][0]) == 0u);
        assert(float_bits(m.rows[1][1]) == float_bits(11.0f));
        assert(float_bits(m.rows[2][0]) == 0u);
        assert(float_bits(m.rows[2][3]) == 0u);
    }
}

void test_matrix48_column_extract_and_matrix64_copy() {
    // source-530: extract_matrix48_column (VA 0x426fa0)
    {
        Matrix48 m;
        for (std::uint32_t r = 0u; r < 3u; ++r) {
            for (std::uint32_t c = 0u; c < 4u; ++c) {
                m.rows[r][c] = bits_to_float(0x3f800000u + r * 0x10u + c);
            }
        }
        PaddedVec3 out;
        out.pad = bits_to_float(0xffffffffu);
        assert(extract_matrix48_column(&m, &out, 2u) == &out);
        assert(float_bits(out.x) == 0x3f800002u);
        assert(float_bits(out.y) == 0x3f800012u);
        assert(float_bits(out.z) == 0x3f800022u);
        assert(float_bits(out.pad) == 0u);

        // Overlap check: output starts at word 1 (byte 4), so output[3] is word 4 (byte 16,
        // which is column 0 row 1). Zeroing output[3] first zeroes y before y is loaded!
        std::uint32_t buf[12];
        for (std::uint32_t k = 0u; k < 12u; ++k) {
            buf[k] = 0x100u + k;
        }
        assert(extract_matrix48_column_bytes(buf, buf + 1, 0u) == buf + 1);
        assert(buf[1] == 0x100u); // output[0] = words[0]
        assert(buf[2] == 0u);     // output[1] = words[4], already zeroed by output[3] = 0
        assert(buf[3] == 0x108u); // output[2] = words[8]
        assert(buf[4] == 0u);     // output[3] = 0
    }

    // source-514: copy_matrix64 (VA 0x426fd0)
    {
        Mat4 src;
        for (std::uint32_t k = 0u; k < 16u; ++k) {
            src.m[k] = bits_to_float(0x7f800001u + k);
        }
        Mat4 dst;
        assert(copy_matrix64(&dst, &src) == &dst);
        for (std::size_t k = 0u; k < 16u; ++k) {
            assert(float_bits(dst.m[k]) == float_bits(src.m[k]));
        }

        // Overlapping forward shift by 16 bytes: block 0 propagates to blocks 1, 2, 3.
        std::uint8_t overlap[80];
        for (std::size_t k = 0u; k < 80u; ++k) {
            overlap[k] = static_cast<std::uint8_t>(k + 1u);
        }
        assert(copy_matrix64_bytes(overlap + 16u, overlap) == overlap + 16u);
        for (std::size_t b = 1u; b < 5u; ++b) {
            for (std::size_t j = 0u; j < 16u; ++j) {
                assert(overlap[b * 16u + j] == static_cast<std::uint8_t>(j + 1u));
            }
        }
    }
}

void test_affine48_to_matrix64_and_basis_initializers() {
    // source-579: affine48_to_matrix64 (VA 0x4271a0)
    {
        Matrix3x4 src;
        for (std::uint32_t k = 0u; k < 12u; ++k) {
            src.values[k] = bits_to_float(0x40000000u + k);
        }
        Mat4 dst;
        for (float& v : dst.m) {
            v = bits_to_float(0xffffffffu);
        }
        assert(affine48_to_matrix64(&dst, src) == &dst);
        // Basis is transposed into rows 0..2 with 4th column = +0.0f.
        for (std::uint32_t r = 0u; r < 3u; ++r) {
            for (std::uint32_t c = 0u; c < 3u; ++c) {
                assert(float_bits(dst.m[r * 4u + c]) == 0x40000000u + c * 3u + r);
            }
            assert(float_bits(dst.m[r * 4u + 3u]) == 0u);
        }
        // Translation occupies row 3 with 4th entry = +0.0f.
        assert(float_bits(dst.m[12]) == 0x40000009u);
        assert(float_bits(dst.m[13]) == 0x4000000au);
        assert(float_bits(dst.m[14]) == 0x4000000bu);
        assert(float_bits(dst.m[15]) == 0u);

        // Overlap order: dst starts 48 bytes before src, so dst+48..+63 overwrites
        // src+0..+15 (column 0 and column 1 word 0) BEFORE the basis snapshot reads them.
        std::uint32_t arena[28]{};
        for (std::uint32_t k = 0u; k < 12u; ++k) {
            arena[12u + k] = 0x200u + k;
        }
        assert(affine48_to_matrix64_bytes(arena, arena + 12u) == arena);
        // dst+48..+63 (arena[12..15]) received translation {0x209, 0x20a, 0x20b, 0}.
        assert(arena[12] == 0x209u);
        assert(arena[13] == 0x20au);
        assert(arena[14] == 0x20bu);
        assert(arena[15] == 0u);
        // Basis column 0 was snapshotted from overwritten arena[12..14], and col 1 row 0 from arena[15]==0.
        assert(arena[0] == 0x209u);
        assert(arena[4] == 0x20au);
        assert(arena[8] == 0x20bu);
        assert(arena[1] == 0u);
        assert(arena[5] == 0x204u);
        assert(arena[9] == 0x205u);
    }

    // source-569: vector3_dot_sse (VA 0x4383e0)
    {
        const Vec3 a{2.0f, -3.0f, 5.0f};
        const Vec3 b{-4.0f, 7.0f, 1.5f};
        assert(float_bits(vector3_dot_sse(a, b)) == float_bits(-21.5f));

        // Verify ((rhs.y*lhs.y) + (rhs.x*lhs.x)) + (rhs.z*lhs.z) association:
        // with x*x = 1e20, y*y = -1e20, z*z = 1.0 -> (py + px) cancels to 0.0, + 1.0 == 1.0.
        const Vec3 cancel_lhs{1e10f, -1e10f, 1.0f};
        const Vec3 cancel_rhs{1e10f, 1e10f, 1.0f};
        assert(float_bits(vector3_dot_sse(cancel_lhs, cancel_rhs)) == float_bits(1.0f));

        // Whereas if px + pz were associated first, result would differ from (py + px) + pz:
        const Vec3 order_lhs{1.0f, 1e10f, -1e10f};
        const Vec3 order_rhs{1.0f, 1e10f, 1e10f};
        assert(float_bits(vector3_dot_sse(order_lhs, order_rhs)) == float_bits(0.0f));
    }

    // source-577: initialize_matrix48_basis (VA 0x438420)
    {
        Matrix48 m;
        for (int r = 0; r < 3; ++r) {
            for (int c = 0; c < 4; ++c) {
                m.rows[r][c] = bits_to_float(0x80000000u);
            }
        }
        initialize_matrix48_basis(&m);
        for (int r = 0; r < 3; ++r) {
            for (int c = 0; c < 4; ++c) {
                const float expected = (r == c) ? 1.0f : 0.0f;
                assert(float_bits(m.rows[r][c]) == float_bits(expected));
            }
        }
    }

    // source-576: initialize_matrix64_basis (VA 0x438480)
    {
        Mat4 m;
        for (float& v : m.m) {
            v = bits_to_float(0xbf800000u);
        }
        initialize_matrix64_basis(&m);
        for (std::size_t i = 0u; i < 16u; ++i) {
            const float expected = (i == 0u || i == 5u || i == 10u) ? 1.0f : 0.0f;
            assert(float_bits(m.m[i]) == float_bits(expected));
        }
        assert(float_bits(m.m[15]) == 0u); // three-axis basis, NOT homogeneous identity
    }
}

void test_physics_allocation_release_and_body_construction_record() {
    // Decomp/native/physics_allocation_release.S (VA 0x438540)
    {
        struct ReleaseLog {
            std::uint32_t* count_ptr = nullptr;
            void* last_block = nullptr;
            std::uint32_t observed_count_at_callback = 0u;
            int calls = 0;
        } log;

        std::uint32_t free_count = 0xffffffffu;
        log.count_ptr = &free_count;

        PhysicsAllocationHooks hooks;
        hooks.free_count = &free_count;
        hooks.free_callback = [](void* block, void* user_data) {
            auto* l = static_cast<ReleaseLog*>(user_data);
            l->last_block = block;
            l->observed_count_at_callback = *l->count_ptr;
            ++l->calls;
        };
        hooks.user_data = &log;

        // Null pointer skips both counter and callback.
        release_physics_allocation(nullptr, hooks);
        assert(free_count == 0xffffffffu);
        assert(log.calls == 0);

        // Non-null increments free_count (wrapping mod 2^32) BEFORE calling callback.
        int dummy = 42;
        release_physics_allocation(&dummy, hooks);
        assert(free_count == 0u);
        assert(log.calls == 1);
        assert(log.last_block == &dummy);
        assert(log.observed_count_at_callback == 0u);

        // Subsequent non-null call increments to 1.
        release_physics_allocation(&dummy, hooks);
        assert(free_count == 1u);
        assert(log.calls == 2);
        assert(log.observed_count_at_callback == 1u);
    }

    // source-610: initialize_body_construction_record (VA 0x438560)
    {
        BodyConstructionRecord rec;
        std::memset(static_cast<void*>(&rec), 0xaa, sizeof(rec));
        rec.untouched_75[0] = 0x12u;
        rec.untouched_75[1] = 0x34u;
        rec.untouched_75[2] = 0x56u;

        std::uint8_t inertia_src[16];
        for (std::size_t k = 0u; k < 16u; ++k) {
            inertia_src[k] = static_cast<std::uint8_t>(0xf0u - k);
        }

        assert(initialize_body_construction_record(
                   &rec, 1250.0f, 0x11223344u, 0x55667788u, inertia_src) == &rec);
        assert(float_bits(rec.scalar) == float_bits(1250.0f));
        assert(rec.owner == 0x11223344u);
        assert(rec.descriptor == 0x55667788u);
        for (std::size_t k = 0u; k < 16u; ++k) {
            assert(rec.vector[k] == inertia_src[k]);
            const float expected_basis = (k == 0u || k == 5u || k == 10u) ? 1.0f : 0.0f;
            assert(float_bits(rec.basis.m[k]) == float_bits(expected_basis));
        }
        assert(float_bits(rec.field_5c) == 0u);
        assert(float_bits(rec.field_60) == 0u);
        assert(float_bits(rec.field_64) == float_bits(0.5f));
        assert(float_bits(rec.field_68) == 0u);
        assert(float_bits(rec.field_6c) == float_bits(0.8f));
        assert(float_bits(rec.field_70) == float_bits(1.0f));
        assert(rec.flag_74 == 0u);
        assert(rec.untouched_75[0] == 0x12u);
        assert(rec.untouched_75[1] == 0x34u);
        assert(rec.untouched_75[2] == 0x56u);
        assert(float_bits(rec.field_78) == float_bits(0.005f));
        assert(float_bits(rec.field_7c) == float_bits(0.01f));
        assert(float_bits(rec.field_80) == float_bits(0.01f));
        assert(float_bits(rec.field_84) == float_bits(0.01f));

        // Aliasing test: vector_source points at &rec (bytes 0x00..0x0F).
        // Snapshot occurs AFTER owner/descriptor/scalar stores and BEFORE basis overwrite.
        rec.basis.m[0] = bits_to_float(0x13579bdfu);
        rec.basis.m[1] = bits_to_float(0x2468ace0u);
        assert(initialize_body_construction_record(
                   &rec, 3.5f, 0xaabbccddu, 0x01020304u, &rec) == &rec);
        std::uint32_t copied_words[4];
        std::memcpy(copied_words, rec.vector, 16u);
        assert(copied_words[0] == float_bits(3.5f));
        assert(copied_words[1] == 0xaabbccddu);
        assert(copied_words[2] == 0x13579bdfu);
        assert(copied_words[3] == 0x2468ace0u);
        assert(float_bits(rec.basis.m[0]) == float_bits(1.0f));
        assert(float_bits(rec.basis.m[1]) == 0u);
    }
}

void test_body_vector_pair_and_scaled_matrix_accumulate() {
    // source-590: accumulate_scaled_matrix_vector (VA 0x4385f0)
    {
        RigidBodyState body;
        body.activation_state = kActivationIslandSleeping;
        body.deactivation_timer = 5.0f;
        body.inverse_inertia_world = {{
            Vec3{0.25f, -0.5f, 0.125f},
            Vec3{0.5f, 0.75f, -0.25f},
            Vec3{-0.125f, 0.25f, 1.0f},
        }};
        body.angular_factor = Vec3{0.5f, 1.0f, 0.25f};
        body.angular_velocity = Vec3{1.0f, -2.0f, 3.0f};

        const Vec3 v{2.0f, -4.0f, 8.0f};
        accumulate_scaled_matrix_vector(body, v);

        // Does not wake body or alter linear_velocity.
        assert(body.activation_state == kActivationIslandSleeping);
        assert(body.deactivation_timer == 5.0f);

        const Vec3 delta = convert_torque_impulse_to_ang_accel(body, v);
        assert(vec_bit_equal(body.angular_velocity,
                             Vec3{1.0f + delta.x, -2.0f + delta.y, 3.0f + delta.z}));

        // Aliasing: passing body.angular_velocity as vector reads all 3 components before storing.
        const Vec3 before = body.angular_velocity;
        const Vec3 alias_delta = convert_torque_impulse_to_ang_accel(body, before);
        accumulate_scaled_matrix_vector(body, body.angular_velocity);
        assert(vec_bit_equal(
            body.angular_velocity,
            Vec3{before.x + alias_delta.x, before.y + alias_delta.y, before.z + alias_delta.z}));
    }

    // source-591: accumulate_body_vector_pair (VA 0x4386f0)
    {
        RigidBodyState body;
        body.activation_state = kActivationIslandSleeping;
        body.deactivation_timer = 2.0f;
        body.inverse_inertia_world = {{
            Vec3{0.2f, 0.03f, -0.04f},
            Vec3{0.03f, 0.3f, 0.02f},
            Vec3{-0.04f, 0.02f, 0.4f},
        }};
        body.linear_velocity = Vec3{1.0f, 2.0f, 3.0f};
        body.angular_velocity = Vec3{-1.0f, 0.5f, 0.25f};
        body.linear_factor = Vec3{1.0f, 0.5f, 0.25f};
        body.angular_factor = Vec3{0.8f, 0.6f, 0.4f};

        // +0.0f and -0.0f inverse_mass early-return without writing either velocity.
        body.inverse_mass = 0.0f;
        accumulate_body_vector_pair(body, Vec3{4.0f, 5.0f, 6.0f}, Vec3{1.0f, -2.0f, 3.0f});
        assert(vec_bit_equal(body.linear_velocity, Vec3{1.0f, 2.0f, 3.0f}));
        assert(vec_bit_equal(body.angular_velocity, Vec3{-1.0f, 0.5f, 0.25f}));

        body.inverse_mass = bits_to_float(0x80000000u); // -0.0f
        accumulate_body_vector_pair(body, Vec3{4.0f, 5.0f, 6.0f}, Vec3{1.0f, -2.0f, 3.0f});
        assert(vec_bit_equal(body.linear_velocity, Vec3{1.0f, 2.0f, 3.0f}));
        assert(vec_bit_equal(body.angular_velocity, Vec3{-1.0f, 0.5f, 0.25f}));

        // Ordinary non-zero inverse_mass updates linear and angular velocities without waking.
        body.inverse_mass = 0.5f;
        const Vec3 imp{4.0f, -6.0f, 8.0f};
        const Vec3 arm{1.5f, -0.5f, 2.0f};
        accumulate_body_vector_pair(body, imp, arm);
        assert(body.activation_state == kActivationIslandSleeping);
        assert(body.deactivation_timer == 2.0f);

        const float sx = imp.x * 1.0f;
        const float sy = 0.5f * imp.y;
        const float sz = 0.25f * imp.z;
        assert(vec_bit_equal(body.linear_velocity,
                             Vec3{1.0f + 0.5f * sx, 2.0f + 0.5f * sy, 3.0f + 0.5f * sz}));
        const Vec3 cross{arm.y * sz - arm.z * sy, arm.z * sx - arm.x * sz, arm.x * sy - arm.y * sx};
        const Vec3 ang_delta = convert_torque_impulse_to_ang_accel(body, cross);
        assert(vec_bit_equal(
            body.angular_velocity,
            Vec3{-1.0f + ang_delta.x, 0.5f + ang_delta.y, 0.25f + ang_delta.z}));

        // Aliasing: vector aliases body.linear_velocity -> angular step reloads UPDATED linear_velocity!
        RigidBodyState alias_body = body;
        alias_body.linear_velocity = Vec3{2.0f, 4.0f, 8.0f};
        alias_body.angular_velocity = Vec3{0.0f, 0.0f, 0.0f};
        accumulate_body_vector_pair(alias_body, alias_body.linear_velocity, arm);

        const Vec3 expected_lin{
            2.0f + 0.5f * (2.0f * 1.0f),
            4.0f + 0.5f * (0.5f * 4.0f),
            8.0f + 0.5f * (0.25f * 8.0f),
        };
        assert(vec_bit_equal(alias_body.linear_velocity, expected_lin));
        const float r_sx = expected_lin.x * 1.0f;
        const float r_sy = 0.5f * expected_lin.y;
        const float r_sz = 0.25f * expected_lin.z;
        const Vec3 r_cross{
            arm.y * r_sz - arm.z * r_sy,
            arm.z * r_sx - arm.x * r_sz,
            arm.x * r_sy - arm.y * r_sx,
        };
        const Vec3 expected_ang = convert_torque_impulse_to_ang_accel(alias_body, r_cross);
        assert(vec_bit_equal(alias_body.angular_velocity, expected_ang));

        // NaN inverse_mass proceeds (does NOT early-return): linear_velocity becomes NaN
        // while angular_velocity still accumulates finite cross-product delta!
        RigidBodyState nan_body = body;
        nan_body.inverse_mass = bits_to_float(0x7fc00000u);
        nan_body.linear_velocity = Vec3{1.0f, 2.0f, 3.0f};
        nan_body.angular_velocity = Vec3{0.0f, 0.0f, 0.0f};
        accumulate_body_vector_pair(nan_body, imp, arm);
        assert(std::isnan(nan_body.linear_velocity.x));
        assert(std::isnan(nan_body.linear_velocity.y));
        assert(std::isnan(nan_body.linear_velocity.z));
        assert(vec_bit_equal(nan_body.angular_velocity, ang_delta));
    }
}

void test_matrix3x4_identity_and_row_pointer() {
    // source-1348: construct_matrix3x4_identity (VA 0x422650)
    {
        struct GuardedMatrix3x4 {
            std::uint32_t before[4];
            Matrix3x4 m;
            std::uint32_t after[4];
        };
        GuardedMatrix3x4 fixture{};
        for (std::uint32_t k = 0u; k < 4u; ++k) {
            fixture.before[k] = 0x11110000u + k;
            fixture.after[k] = 0x22220000u + k;
        }
        const std::uint32_t poison[12] = {
            0x80000000u, 0x7f800001u, 0x7fc12345u, 0xff800000u,
            0xdeadbeefu, 0x00000001u, 0xffffffffu, 0xbf800000u,
            0x42424242u, 0x80000000u, 0x7f800000u, 0x12345678u,
        };
        for (std::size_t k = 0u; k < 12u; ++k) {
            fixture.m.values[k] = bits_to_float(poison[k]);
        }

        assert(construct_matrix3x4_identity(&fixture.m) == &fixture.m);
        for (std::size_t k = 0u; k < 12u; ++k) {
            const std::uint32_t expected = (k == 0u || k == 4u || k == 8u) ? 0x3f800000u : 0u;
            assert(float_bits(fixture.m.values[k]) == expected);
        }
        for (std::uint32_t k = 0u; k < 4u; ++k) {
            assert(fixture.before[k] == 0x11110000u + k);
            assert(fixture.after[k] == 0x22220000u + k);
        }
    }

    // source-765: initialize_matrix3x4_identity (VA 0x422700)
    {
        struct GuardedMatrix3x4 {
            std::uint32_t before[4];
            Matrix3x4 m;
            std::uint32_t after[4];
        };
        GuardedMatrix3x4 fixture{};
        for (std::uint32_t k = 0u; k < 4u; ++k) {
            fixture.before[k] = 0xaaaa0000u + k;
            fixture.after[k] = 0xbbbb0000u + k;
        }
        for (std::size_t k = 0u; k < 12u; ++k) {
            fixture.m.values[k] = bits_to_float(0x80000000u | static_cast<std::uint32_t>(k + 1u));
        }

        initialize_matrix3x4_identity(&fixture.m);
        for (std::size_t k = 0u; k < 12u; ++k) {
            const std::uint32_t expected = (k == 0u || k == 4u || k == 8u) ? 0x3f800000u : 0u;
            assert(float_bits(fixture.m.values[k]) == expected);
        }
        for (std::uint32_t k = 0u; k < 4u; ++k) {
            assert(fixture.before[k] == 0xaaaa0000u + k);
            assert(fixture.after[k] == 0xbbbb0000u + k);
        }
    }

    // Decomp/native/matrix_row_pointer.S (VA 0x438410)
    {
        Matrix48 m{};
        for (std::uint32_t r = 0u; r < 3u; ++r) {
            assert(matrix48_row_pointer(&m, r) == &m.rows[r][0]);
            const Matrix48& cm = m;
            assert(matrix48_row_pointer(&cm, r) == &cm.rows[r][0]);
            assert(matrix48_row_pointer_bytes(&m, r) == static_cast<void*>(&m.rows[r][0]));
            assert(matrix48_row_pointer_bytes(&cm, r) == static_cast<const void*>(&cm.rows[r][0]));
        }
        // 32-bit `shl eax, 4` wraparound semantics on byte helper.
        std::uint8_t buf[64]{};
        assert(matrix48_row_pointer_bytes(buf, 0x10000000u) == buf);
        assert(matrix48_row_pointer_bytes(buf, 0x10000002u) == buf + 32u);
    }
}

void test_vector3_normalize_and_basis_from_vectors() {
    // Decomp/native/vector3_normalize.S (VA 0x426D90)
    {
        // Standard normalization.
        Vec3 v{3.0f, 4.0f, 0.0f};
        normalize_vector3(&v);
        assert(vec_approx_equal(v, Vec3{0.6f, 0.8f, 0.0f}, 1e-6f));

        Vec3 v2{1.0f, 2.0f, -2.0f};
        normalize_vector3(&v2);
        assert(vec_approx_equal(v2, Vec3{1.0f / 3.0f, 2.0f / 3.0f, -2.0f / 3.0f}, 1e-6f));

        // Degenerate vectors (zeros, negative zeros, exact epsilon) -> (0, 0, 1).
        Vec3 zero{0.0f, 0.0f, 0.0f};
        normalize_vector3(&zero);
        assert(float_bits(zero.x) == 0u);
        assert(float_bits(zero.y) == 0u);
        assert(float_bits(zero.z) == 0x3f800000u);

        Vec3 neg_zero{bits_to_float(0x80000000u), bits_to_float(0x80000000u), bits_to_float(0x80000000u)};
        normalize_vector3(&neg_zero);
        assert(float_bits(neg_zero.x) == 0u);
        assert(float_bits(neg_zero.y) == 0u);
        assert(float_bits(neg_zero.z) == 0x3f800000u);

        Vec3 at_eps{kVectorNormalizeEpsilon, -kVectorNormalizeEpsilon, kVectorNormalizeEpsilon};
        normalize_vector3(&at_eps);
        assert(float_bits(at_eps.x) == 0u);
        assert(float_bits(at_eps.y) == 0u);
        assert(float_bits(at_eps.z) == 0x3f800000u);

        // Short-circuit order and hook invocation verification.
        struct HookLog {
            int abs_calls = 0;
            int sqrt_calls = 0;
            float last_sqrt_input = 0.0f;
        };
        auto run_with_log = [](Vec3 input, HookLog& log) {
            Vector3NormalizeHooks hooks;
            hooks.user_data = &log;
            hooks.abs_fn = [](float val, void* ud) -> float {
                ++static_cast<HookLog*>(ud)->abs_calls;
                return std::fabs(val);
            };
            hooks.sqrt_fn = [](float val, void* ud) -> float {
                auto* l = static_cast<HookLog*>(ud);
                ++l->sqrt_calls;
                l->last_sqrt_input = val;
                return static_cast<float>(std::sqrt(static_cast<double>(val)));
            };
            normalize_vector3(&input, hooks);
            return input;
        };

        // |x| > epsilon short-circuits after 1 abs call.
        HookLog log_x;
        const Vec3 res_x = run_with_log(Vec3{2.0e-6f, 0.0f, 0.0f}, log_x);
        assert(log_x.abs_calls == 1);
        assert(log_x.sqrt_calls == 1);
        assert(vec_approx_equal(res_x, Vec3{1.0f, 0.0f, 0.0f}, 1e-6f));

        // |x| <= eps, |y| > eps -> 2 abs calls.
        HookLog log_y;
        const Vec3 res_y = run_with_log(Vec3{0.0f, -2.0e-6f, 0.0f}, log_y);
        assert(log_y.abs_calls == 2);
        assert(log_y.sqrt_calls == 1);
        assert(vec_approx_equal(res_y, Vec3{0.0f, -1.0f, 0.0f}, 1e-6f));

        // |x|,|y| <= eps, |z| > eps -> 3 abs calls.
        HookLog log_z;
        const Vec3 res_z = run_with_log(Vec3{0.0f, 0.0f, -2.0e-6f}, log_z);
        assert(log_z.abs_calls == 3);
        assert(log_z.sqrt_calls == 1);
        assert(vec_approx_equal(res_z, Vec3{0.0f, 0.0f, -1.0f}, 1e-6f));

        // Degenerate -> 3 abs calls, 0 sqrt calls.
        HookLog log_deg;
        const Vec3 res_deg = run_with_log(Vec3{5.0e-7f, -5.0e-7f, 5.0e-7f}, log_deg);
        assert(log_deg.abs_calls == 3);
        assert(log_deg.sqrt_calls == 0);
        assert(vec_bit_equal(res_deg, Vec3{0.0f, 0.0f, 1.0f}));

        // NaN takes the non-degenerate branch (comiss sets CF=1 for unordered, so jb branches).
        Vec3 nan_v{bits_to_float(0x7fc00000u), 0.0f, 0.0f};
        normalize_vector3(&nan_v);
        assert(std::isnan(nan_v.x));
        assert(std::isnan(nan_v.y));
        assert(std::isnan(nan_v.z));
    }

    // Decomp/native/matrix_basis_from_vectors.S (VA 0x4582A0)
    {
        Matrix3x4 mat{};
        mat.values[9] = 10.5f;
        mat.values[10] = bits_to_float(0x80000000u); // -0.0f sentinel in untouched translation
        mat.values[11] = -3.25f;

        // Canonical forward = (0, 0, 2), up = (0, 3, 0) -> identity 3x3 basis, translation preserved.
        build_matrix_basis_from_vectors(&mat, Vec3{0.0f, 0.0f, 2.0f}, Vec3{0.0f, 3.0f, 0.0f});
        assert(vec_approx_equal(Vec3{mat.values[0], mat.values[1], mat.values[2]}, Vec3{1.0f, 0.0f, 0.0f}, 1e-6f));
        assert(vec_approx_equal(Vec3{mat.values[3], mat.values[4], mat.values[5]}, Vec3{0.0f, 1.0f, 0.0f}, 1e-6f));
        assert(vec_approx_equal(Vec3{mat.values[6], mat.values[7], mat.values[8]}, Vec3{0.0f, 0.0f, 1.0f}, 1e-6f));
        assert(float_bits(mat.values[9]) == float_bits(10.5f));
        assert(float_bits(mat.values[10]) == 0x80000000u);
        assert(float_bits(mat.values[11]) == float_bits(-3.25f));

        // Non-trivial oblique forward and up vectors produce right-handed orthonormal rows.
        Matrix3x4 oblique{};
        build_matrix_basis_from_vectors(&oblique, Vec3{1.0f, 1.0f, 0.0f}, Vec3{0.0f, 1.0f, 0.0f});
        const Vec3 r0{oblique.values[0], oblique.values[1], oblique.values[2]};
        const Vec3 r1{oblique.values[3], oblique.values[4], oblique.values[5]};
        const Vec3 r2{oblique.values[6], oblique.values[7], oblique.values[8]};
        const float inv_sqrt2 = static_cast<float>(1.0 / std::sqrt(2.0));
        assert(vec_approx_equal(r2, Vec3{inv_sqrt2, inv_sqrt2, 0.0f}, 1e-6f));
        assert(vec_approx_equal(r0, Vec3{0.0f, 0.0f, -1.0f}, 1e-6f));
        assert(vec_approx_equal(r1, Vec3{-inv_sqrt2, inv_sqrt2, 0.0f}, 1e-6f));

        // Degenerate forward falls back to row2 = (0, 0, 1) and still builds valid basis.
        Matrix3x4 deg{};
        build_matrix_basis_from_vectors(&deg, Vec3{0.0f, 0.0f, 0.0f}, Vec3{0.0f, 1.0f, 0.0f});
        assert(vec_approx_equal(Vec3{deg.values[0], deg.values[1], deg.values[2]}, Vec3{1.0f, 0.0f, 0.0f}, 1e-6f));
        assert(vec_approx_equal(Vec3{deg.values[3], deg.values[4], deg.values[5]}, Vec3{0.0f, 1.0f, 0.0f}, 1e-6f));
        assert(vec_approx_equal(Vec3{deg.values[6], deg.values[7], deg.values[8]}, Vec3{0.0f, 0.0f, 1.0f}, 1e-6f));

        // Hook logs both normalize_vec3 calls in exact order (row 2 first, then row 0).
        struct BasisLog {
            int calls = 0;
            Vec3 seen[2]{};
        } log;
        MatrixBasisHooks hooks;
        hooks.user_data = &log;
        hooks.normalize_vec3 = [](Vec3* vec, void* ud) {
            auto* l = static_cast<BasisLog*>(ud);
            assert(l->calls < 2);
            l->seen[l->calls++] = *vec;
            normalize_vector3(vec);
        };
        Matrix3x4 hooked{};
        build_matrix_basis_from_vectors(&hooked, Vec3{0.0f, 0.0f, 4.0f}, Vec3{0.0f, 5.0f, 0.0f}, hooks);
        assert(log.calls == 2);
        assert(vec_bit_equal(log.seen[0], Vec3{0.0f, 0.0f, 4.0f}));
        assert(vec_approx_equal(log.seen[1], Vec3{5.0f, 0.0f, 0.0f}, 1e-6f));
    }
}

void test_matrix48_copy_storage_and_absolute() {
    // source-690: copy_matrix48_storage (VA 0x467E10)
    {
        struct GuardedMatrix48 {
            std::uint32_t before[4];
            Matrix48 m;
            std::uint32_t after[4];
        };
        GuardedMatrix48 dst{};
        Matrix48 src{};
        for (std::uint32_t k = 0u; k < 4u; ++k) {
            dst.before[k] = 0x55550000u + k;
            dst.after[k] = 0x66660000u + k;
        }
        const std::uint32_t words[12] = {
            0x7f800001u, 0x80000000u, 0x3f800000u, 0xdeadbeefu,
            0x7fc12345u, 0xff800000u, 0x00000001u, 0xcafebabeu,
            0xbf800000u, 0x007fffffu, 0x7f800000u, 0xfeedfaceu,
        };
        for (std::size_t r = 0u; r < 3u; ++r) {
            for (std::size_t c = 0u; c < 4u; ++c) {
                src.rows[r][c] = bits_to_float(words[r * 4u + c]);
            }
        }

        copy_matrix48_storage(&dst.m, &src);
        for (std::size_t r = 0u; r < 3u; ++r) {
            for (std::size_t c = 0u; c < 4u; ++c) {
                assert(float_bits(dst.m.rows[r][c]) == words[r * 4u + c]);
            }
        }
        for (std::uint32_t k = 0u; k < 4u; ++k) {
            assert(dst.before[k] == 0x55550000u + k);
            assert(dst.after[k] == 0x66660000u + k);
        }

        // Overlapping forward propagation: dst = src + 4 propagates word 0 across all 12 words.
        std::uint32_t overlap[16];
        for (std::uint32_t k = 0u; k < 16u; ++k) {
            overlap[k] = 0x100u + k;
        }
        copy_matrix48_storage_bytes(overlap + 1u, overlap);
        assert(overlap[0] == 0x100u);
        for (std::uint32_t k = 1u; k <= 12u; ++k) {
            assert(overlap[k] == 0x100u);
        }
        assert(overlap[13] == 0x10du);

        // Overlapping forward shift by 16 bytes: row 0 propagates into rows 1 and 2.
        for (std::uint32_t k = 0u; k < 16u; ++k) {
            overlap[k] = 0x200u + k;
        }
        copy_matrix48_storage_bytes(overlap + 4u, overlap);
        for (std::uint32_t r = 1u; r <= 3u; ++r) {
            for (std::uint32_t c = 0u; c < 4u; ++c) {
                assert(overlap[r * 4u + c] == 0x200u + c);
            }
        }
    }

    // Decomp/native/matrix3_absolute.S (VA 0x47AD90)
    {
        Matrix48 src{};
        src.rows[0][0] = -1.5f;
        src.rows[0][1] = 2.25f;
        src.rows[0][2] = bits_to_float(0x80000000u); // -0.0f -> +0.0f
        src.rows[0][3] = -99.0f;                     // padding ignored, output zeroed
        src.rows[1][0] = bits_to_float(0xff800000u); // -inf -> +inf
        src.rows[1][1] = -0.125f;
        src.rows[1][2] = 0.0f;
        src.rows[1][3] = bits_to_float(0xdeadbeefu);
        src.rows[2][0] = bits_to_float(0xffc01234u); // -qNaN -> +qNaN
        src.rows[2][1] = -7.0f;
        src.rows[2][2] = 3.5f;
        src.rows[2][3] = -1.0f;

        Matrix48 dst{};
        for (int r = 0; r < 3; ++r) {
            for (int c = 0; c < 4; ++c) {
                dst.rows[r][c] = bits_to_float(0xffffffffu);
            }
        }

        assert(matrix48_absolute(&src, &dst) == &dst);
        assert(float_bits(dst.rows[0][0]) == float_bits(1.5f));
        assert(float_bits(dst.rows[0][1]) == float_bits(2.25f));
        assert(float_bits(dst.rows[0][2]) == 0u);
        assert(float_bits(dst.rows[0][3]) == 0u);
        assert(float_bits(dst.rows[1][0]) == 0x7f800000u);
        assert(float_bits(dst.rows[1][1]) == float_bits(0.125f));
        assert(float_bits(dst.rows[1][2]) == 0u);
        assert(float_bits(dst.rows[1][3]) == 0u);
        assert((float_bits(dst.rows[2][0]) & 0x80000000u) == 0u && std::isnan(dst.rows[2][0]));
        assert(float_bits(dst.rows[2][1]) == float_bits(7.0f));
        assert(float_bits(dst.rows[2][2]) == float_bits(3.5f));
        assert(float_bits(dst.rows[2][3]) == 0u);

        // In-place aliasing (dst == src) matches out-of-place bit-for-bit.
        Matrix48 inplace = src;
        assert(matrix48_absolute(&inplace, &inplace) == &inplace);
        for (int r = 0; r < 3; ++r) {
            for (int c = 0; c < 4; ++c) {
                assert(float_bits(inplace.rows[r][c]) == float_bits(dst.rows[r][c]));
            }
        }

        // Hook verifies exact reverse evaluation order: [2][2] down to [0][0].
        struct AbsOrderLog {
            std::vector<float> inputs;
        } log;
        MatrixAbsoluteHooks hooks;
        hooks.user_data = &log;
        hooks.abs_fn = [](float val, void* ud) -> float {
            static_cast<AbsOrderLog*>(ud)->inputs.push_back(val);
            return std::fabs(val);
        };
        Matrix48 ordered_src{};
        ordered_src.rows[0][0] = -1.0f;
        ordered_src.rows[0][1] = -2.0f;
        ordered_src.rows[0][2] = -3.0f;
        ordered_src.rows[1][0] = -4.0f;
        ordered_src.rows[1][1] = -5.0f;
        ordered_src.rows[1][2] = -6.0f;
        ordered_src.rows[2][0] = -7.0f;
        ordered_src.rows[2][1] = -8.0f;
        ordered_src.rows[2][2] = -9.0f;
        Matrix48 ordered_dst{};
        assert(matrix48_absolute(&ordered_src, &ordered_dst, hooks) == &ordered_dst);
        assert(log.inputs.size() == 9u);
        const float expected_order[9] = {
            -9.0f, -8.0f, -7.0f, -6.0f, -5.0f, -4.0f, -3.0f, -2.0f, -1.0f,
        };
        for (std::size_t k = 0u; k < 9u; ++k) {
            assert(float_bits(log.inputs[k]) == float_bits(expected_order[k]));
        }
    }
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
    test_pedals_and_manual_offset();
    test_pace_target_speed_and_body_integration();
    test_lane_count();
    test_vehicle_inputs();
    test_tick_drive();
    test_skid_state_and_speedup_integration();
    test_yaw_damping_and_body_integration();
    test_vector3_and_matrix48_ref_constructors();
    test_matrix48_column_extract_and_matrix64_copy();
    test_affine48_to_matrix64_and_basis_initializers();
    test_physics_allocation_release_and_body_construction_record();
    test_body_vector_pair_and_scaled_matrix_accumulate();
    test_matrix3x4_identity_and_row_pointer();
    test_vector3_normalize_and_basis_from_vectors();
    test_matrix48_copy_storage_and_absolute();
    std::cout << "PASS: test-vehicle\n";
    return 0;
}
