# Vehicle Subsystem (`integrated`)

Portable C++17 behavioral recovery for the first-party `elPhysBody` rigid-body boundary
and `gaVehiclePhys` / `gaSpring` / `gaPlayerLocal` / `gaNodeTracker` suspension, combined tire
forces, pace/input control, skid/yaw handling math, and 4-wheel force pipeline in `Game.exe`
(SHA-256 `2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2`).

- **Tier-3 classification:** `high_level_unmatched` (`0` compiler-built matching-byte credit).
- **Evidence sources:**
  - `ReRiff/NativeLinux/reference/vehicle-body-access.asm`
  - `ReRiff/NativeLinux/reference/vehicle-angular-access.asm`
  - `ReRiff/NativeLinux/reference/vehicle-force-access.asm`
  - `ReRiff/NativeLinux/reference/vehicle-behavior-methods.json`
  - `ReRiff/NativeLinux/vehicle_body.hpp`, `vehicle_behavior.hpp`, `vehicle_suspension.hpp`, `vehicle_tires.hpp`, `driving.hpp`, `track_math.hpp`, and `PHYSICS-RECOVERY.md`
  - `gaVehiclePhys::phys_applySuspAndTyreForces_HI` and `elMatrix::setToYRotMatrix` / `operator*=`

## Verified Offsets and RVAs

| Symbol / Offset | Value | Notes |
| --- | --- | --- |
| `kBodyPointerOffset` | `0x78` | `elPhysBody` -> `btRigidBody*` |
| `kCollisionFlagsOffset` | `0xCC` | Static (`0x1`) / kinematic (`0x2`) bitmask tested with `0x3` |
| `kActivationStateOffset` | `0xD8` | `1` active, `2` sleeping, `4` disable deactivation, `5` disable sim |
| `kDeactivationTimerOffset` | `0xDC` | Reset to `0.0f` when waking eligible bodies |
| `kInverseInertiaWorldOffset` | `0x100` | 3 world-space rows (`+0x100`, `+0x110`, `+0x120`) |
| `kLinearVelocityOffset` | `0x130` | `Vec3` linear velocity |
| `kAngularVelocityOffset` | `0x140` | `Vec3` angular velocity |
| `kInverseMassOffset` | `0x150` | Scalar inverse mass |
| `kLinearFactorOffset` | `0x154` | `Vec3` per-axis linear scale |
| `kTotalForceOffset` | `0x194` | `Vec3` accumulated force |
| `kTotalTorqueOffset` | `0x1A4` | `Vec3` accumulated torque |
| `kAngularFactorOffset` | `0x218` | `Vec3` per-axis angular scale |
| `kBodyVtableRva` | `0x5F982C` | `elPhysBody` vtable (`VA 0x9F982C`) |
| `kNodeFlagForceStick` / `kNodeFlagReleaseStick` | `0x8000` / `0x20000` | Track node adhesion flags |
| `kSurface*` | `0, 1, 6, 7, 9, 13` | Tarmac (default), dirt, ice, wet, sand, grass |

| Function | RVA | Implemented C++ Entry Point |
| --- | --- | --- |
| `elPhysBody::getVel` | `0x3B0B0` | `get_linear_velocity` |
| `elPhysBody::setVel` | `0x3B0E0` | `set_linear_velocity` |
| `elPhysBody::getAngVel` | `0x3B160` | `get_angular_velocity` |
| `elPhysBody::setAngVel` | `0x3B190` | `set_angular_velocity` |
| `elPhysBody::applyForce` (slot +32) | `0x3B660` | `apply_force_at_position` |
| `elPhysBody::convertTorqueImpulseToAngAccel` | `0x3B8B0` | `convert_torque_impulse_to_ang_accel` |
| `elPhysBody::convertLinearImpulseToAccel` | `0x3B990` | `convert_linear_impulse_to_accel` |
| `elPhysBody::getTotalTorque` | `0x3B9F0` | `get_total_torque` |
| `elPhysBody::getTotalForce` | `0x3BA20` | `get_total_force` |
| `elPhysBody::applyTorque` (slot +36) | `0x3BB50` | `apply_torque` |
| `elMatrix::setToYRotMatrix` / `operator*=` | `0x58420` / `0x59300` | `compute_steered_wheel_frame` |
| `gaSpring::getMatchingFriction` | `0x2FD99C` | `matching_friction` |
| `gaSpring::tick` | `0x2FDB0C` | `Spring::tick` |
| `gaVehiclePhys::phys_calcSteerAngle` | `0x285178` | `compute_steer_limit`, `compute_steering_angle` |
| `gaVehiclePhys::phys_calcGrip` | `0x283F24` | `compute_grip` |
| `gaVehiclePhys::phys_calcLatFriction` | `0x282CC8` | `compute_lateral_friction` |
| `gaVehiclePhys::phys_calcForwardFriction` | `0x281F38` | `compute_forward_friction` |
| `gaVehiclePhys::shouldStickToTrack` | `0x2832EC` | `should_stick_to_track` |
| `gaVehiclePhys::phys_applySuspAndTyreForces_HI` (suspension) | `0x285328` | `suspension_gradient_cosine`, `compute_wheel_suspension` |
| `gaVehiclePhys::phys_applySuspAndTyreForces_HI` (drive & tire forces) | `0x285328` | `compute_wheel_drive_weight`, `compute_wheel_drive_weights`, `compute_wheel_tire_forces` |
| `gaPlayerLocal::calcAutoAccelBrake` | `0x211A20` | `auto_accel_brake` |
| `gaPlayerLocal::tickInput` (manual offset expression) | `0x212844` | `manual_speed_offset` |
| `gaPlayerLocal::tickTargetSpeed` | `0x211B14` | `tick_target_speed` |
| `gaNodeTracker::getNumLanes_DAT` | `0x207AE4` | `compute_lane_count` |
| `gaVehiclePhys::phys_tickInputs` | `0x283398` | `tick_vehicle_inputs` |
| `gaVehiclePhys::phys_tickDrive` | `0x282B34` | `tick_drive` |
| `gaVehiclePhys::phys_calcSkid` | `0x282208` | `compute_skid_state` |
| `gaVehiclePhys::phys_applySkidSpeedup` | `0x285028` | `compute_skid_speedup` |
| `gaVehiclePhys::phys_applyYawDamping` | `0x282EE8` | `compute_yaw_damping` |
| Integrated 4-wheel force pipeline | — | `apply_four_wheel_forces` |
| `WheelContact` force bridge | — | `apply_wheel_contact_force` |
| `PaceResult` / `SkidForce` / `YawResult` body bridges | — | `apply_pace_result`, `apply_skid_force`, `apply_yaw_result` |

## Complete `PHYSICS-RECOVERY.md` Integration

1. **Pace, Pedals & Lane Width** (`auto_accel_brake`, `manual_speed_offset`, `tick_target_speed`, `compute_lane_count`):
   - `auto_accel_brake` preserves separate acceleration (`1.34112f`) and braking (`4.4704f`) response ranges, speed feed-forward `(speed / 44.704f) * 0.01f`, active-race `[-1, 1]` clamping, and ramp braking suppression.
   - `manual_speed_offset` computes manual drive impulse offsets (separate from `auto_accel_brake`) with `[0, 1]` pedal clamps and `-pace_speed` lower bound.
   - `tick_target_speed` tracks pace error through `Spring`, applies `dead_zone(..., 0.001f, 1.0f)`, scales against `top_speed` or `8.9408f`, respects `speed_override` and `on_ramp`, and outputs `PaceResult::apply_velocity` for `apply_pace_result` -> `set_linear_velocity` (waking eligible bodies).
   - `compute_lane_count` interpolates asymmetric left/right node widths with the missing-node fallback of `3.0f`.
2. **Input State Machine, Drive Impulse, Skid & Yaw Damping** (`tick_vehicle_inputs`, `tick_drive`, `compute_skid_state`, `compute_skid_speedup`, `compute_yaw_damping`):
   - `tick_vehicle_inputs` handles `disabled` zeroing (preserving `auxiliary`), steering reversal snapping, onset/pedal smoothing, `track_angle`, drift button/timer blending, countersteering latch exit (`drift_release <= 0`), and `peak_drift`.
   - `tick_drive` computes `drive_force = mass * gear_torque`, slope-projected or full forward direction, and manual/boost `DriveImpulse` clamped to avoid reversing past zero speed.
   - `compute_skid_state` and `compute_skid_speedup` recover smoke/burnout/braking thresholds (including neutral `gear == 0` suppression) and the 2-contact center boost force (preserving intentional zero-force wake calls via `apply_skid_force` -> `apply_force_at_position(..., Vec3{})`).
   - `compute_yaw_damping` recovers tire yaw-torque cancellation, lateral response latch, `travel >= 0.001f` angular damping with `|yaw| > 6` override, lane-blended drift angle limits (`steering_bias`), and `apply_yaw_result` (applying torque without waking, then `set_angular_velocity` with wake).
3. **Spring & Handling Helpers** (`Spring::tick`, `matching_friction`, `compute_steer_limit`, `compute_steering_angle`, `compute_grip`, `compute_lateral_friction`, `compute_forward_friction`, `should_stick_to_track`) preserve the original intermediate `float` stores and `double` arithmetic from `Game.exe`:
   - `matching_friction` interpolates the 30-row `gaSpring` table (`k` in `[10, 300]`) with linear extrapolation below `10` and above `300`.
   - `compute_steering_angle` applies speed-dependent `compute_steer_limit`, low-speed heading fallback (`|v|^2 < 1`), drift bias reduction, `self_steer` clamping, and `exit_angle_degrees` widening.
   - `compute_lateral_friction` dispatches on surface type (`1` dirt, `9` sand, `7` wet, `6` ice, `13` grass, else tarmac), throttle lift-off, lane-interpolated drift grip, and braking blend.
4. **Per-Wheel Suspension** (`compute_wheel_suspension`):
   - Enforces non-stick `max(compression, 0)` or stick adhesion cutoff (`0.001 - wheel_extent * 0.5`).
   - Replaces steep contact normals (`dot(normal, road_up) < cos(40 deg)`) with `road_up`.
   - Computes wheel-point velocity (`velocity + angular_velocity x world_point`), spring load, optional exponential load smoothing against `previous_load`, and normal damping force `mass * load`.
5. **Drive Allocation & Combined Tire Forces** (`compute_wheel_drive_weights`, `compute_wheel_tire_forces`):
   - Allocates front (`index < 2`) vs rear (`index >= 2`) drive bias only for eligible wheels with `dot(body_up, contact_normal) >= 0`, dividing by `max(sum, 0.5f)`.
   - Computes slope blend (`40..60 deg`), slip grip (`compute_grip` + `grip_reduction`), body-alignment tilt clamp `[0.2, 1.0]`, load equalisation, traction attenuation, `50.0` lateral cap, per-step lateral speed clamping, unnormalized projected `side` vector, slope drive direction correction, and climb `slope_aid`.
6. **Integrated Rigid-Body Step** (`apply_four_wheel_forces`):
   - Counts grounded wheels (`contact.in_contact`), computes drive weights, and for each wheel runs `compute_steered_wheel_frame` (front wheels steered by `steer_angle`, rear wheels unsteered) -> `compute_wheel_suspension` -> `compute_wheel_tire_forces` -> `apply_wheel_contact_force` onto `RigidBodyState`, updating `previous_smoothed_loads` and accumulating `lateral_speed_travel_total` with a `double` intermediate before storing to `float`.

## Build and Test

```sh
g++ -O2 -g -std=c++17 -Wall -Wextra -Wpedantic -Werror \
  -I/home/afton/.dev/RiffRacer/Decomp/recovered/subsystems \
  /home/afton/.dev/RiffRacer/Decomp/recovered/subsystems/vehicle/vehicle.cpp \
  /home/afton/.dev/RiffRacer/Decomp/recovered/subsystems/vehicle/test_vehicle.cpp \
  -o /tmp/test-vehicle -lm && /tmp/test-vehicle && rm -f /tmp/test-vehicle
```
