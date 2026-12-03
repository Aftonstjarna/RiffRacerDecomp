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

    // rel_pos = (1.25, -0.25, 2.5) x (150, 4000, 1200)
    // x = -0.25*1200 - 2.5*4000 = -300 - 10000 = -10300
    // y = 2.5*150 - 1.25*1200 = 375 - 1500 = -1125
    // z = 1.25*4000 - (-0.25)*150 = 5000 + 37.5 = 5037.5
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

} // namespace

int main() {
    test_activation_and_flags_matrix();
    test_velocity_accessors_and_view();
    test_off_center_force_and_conversions();
    test_steered_wheel_frame_and_contact_integration();
    std::cout << "PASS: test-vehicle\n";
    return 0;
}
