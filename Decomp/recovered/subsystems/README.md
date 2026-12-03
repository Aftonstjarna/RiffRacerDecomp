# Integrated Tier-3 Subsystem Recovery

This library consolidates behavioral C++17 recovery into buildable, linked
subsystems sharing canonical types in [`common/types.hpp`](common/types.hpp),
rather than keeping isolated per-function batches.

## Build and test

```sh
make -C Decomp/recovered test-subsystems
```

Builds `libsubsystems.a` and runs `test-trackgen` and `test-render` with
`-std=c++17 -O2 -Wall -Wextra -Wpedantic -Werror`.

## Subsystems and priority order

1. **`trackgen/`** (`integrated`): consolidates `gaAudioAnalysis` stages
   (`analysis_volume`, `feature_matrix`, `rhythm`, `sbic_sections`, and
   `volume_bars`) and deduplicates `snap_sections_to_bars` and
   `measure_section_loudness`.
2. **`render/`** (`integrated`): portable C++17 integration of `elMatrix.scaleBy`,
   `wsShader` base initialization, and column-major binding cleanup.
3. **`vehicle/`** (`scaffold`): verified `elPhysBody` offsets and velocity
   accessor RVAs ready for steered wheel transforms and rigid-body contact
   integration.
4. **Conventions for new Tier-3 targets:** reuse types from `common/types.hpp`,
   prioritize first-party `ga*` / `el*` / `ws*` code over third-party libraries
   (Bullet, Lua, MSVC STL, mpg123), and require genuine `original_*` oracle
   comparisons (no `LIMIT:` / C++-only assertions).
