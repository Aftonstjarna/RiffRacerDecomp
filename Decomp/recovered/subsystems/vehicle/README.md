# Vehicle Subsystem (`integrated`)

Portable C++17 behavioral recovery for the first-party `elPhysBody` rigid-body boundary
and `gaVehiclePhys` steered wheel frame / contact force integration in `Game.exe`
(SHA-256 `2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2`).

- **Tier-3 classification:** `high_level_unmatched` (`0` compiler-built matching-byte credit).
- **Evidence sources:**
  - `ReRiff/NativeLinux/reference/vehicle-body-access.asm`
  - `ReRiff/NativeLinux/reference/vehicle-angular-access.asm`
  - `ReRiff/NativeLinux/reference/vehicle-force-access.asm`
  - `ReRiff/NativeLinux/vehicle_body.hpp` and `ReRiff/NativeLinux/PHYSICS-RECOVERY.md`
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
| `WheelContact` force bridge | — | `apply_wheel_contact_force` |

## Build and Test

```sh
g++ -O2 -g -std=c++17 -Wall -Wextra -Wpedantic -Werror \
  -I/home/afton/.dev/RiffRacer/Decomp/recovered/subsystems \
  /home/afton/.dev/RiffRacer/Decomp/recovered/subsystems/vehicle/vehicle.cpp \
  /home/afton/.dev/RiffRacer/Decomp/recovered/subsystems/vehicle/test_vehicle.cpp \
  -o /tmp/test-vehicle -lm && /tmp/test-vehicle && rm -f /tmp/test-vehicle
```
