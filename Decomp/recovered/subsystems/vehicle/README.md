# Vehicle subsystem scaffold

This directory holds shared layout constants and types for recovering the remaining
first-party vehicle physics routines in `Game.exe`:

- `elPhysBody` offsets and velocity getter/setter RVAs (`vehicle.hpp`), aligned with
  `ReRiff/NativeLinux/PHYSICS-RECOVERY.md` (which already validates 21,447 force and
  input cases against the original binary).

## Next Tier-3 priority targets

1. **Steered wheel transforms** — wheel hub/steering visual and collision frame updates.
2. **Rigid-body contact integration** — connecting `gaVehiclePhys` suspension/tire
   impulses to `elPhysBody` linear/angular velocity setters (`0x3B0E0` / `0x3B190`)
   and body activation state (`+0xD8` / `+0xDC`), which unblocks `--drive` in a
   native runtime.
