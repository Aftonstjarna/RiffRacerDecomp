# Integrated Tier-3 Subsystem Recovery

This library consolidates behavioral C++17 recovery into buildable, linked
subsystems sharing canonical types in [`common/types.hpp`](common/types.hpp),
rather than keeping isolated per-function batches.

## Build and test

```sh
make -C Decomp/recovered test-subsystems
```

Builds `libsubsystems.a` and runs `test-trackgen`, `test-render`, `test-vfs`,
`test-resource`, `test-decode-worker`, and `test-network` with
`-std=c++17 -O2 -Wall -Wextra -Wpedantic -Werror`.

## Subsystems and priority order

1. **`trackgen/`** (`integrated`): consolidates `gaAudioAnalysis` stages
   (`analysis_volume`, `feature_matrix`, `rhythm`, `sbic_sections`, and
   `volume_bars`) and deduplicates `snap_sections_to_bars` and
   `measure_section_loudness`.
2. **`render/`** (`integrated`): portable C++17 integration of `elMatrix.scaleBy`,
   `wsShader` base initialization, and column-major binding cleanup.
3. **`vfs/`** (`integrated`): linked VFS record disposal chain
   (`dispose_record -> release_storage -> inflate_end`) preserving late field
   reloads across callbacks (`source-2228`, `source-2229`, `source-2230`).
4. **`resource/`** (`integrated`): `ResourceInstance` destructor and secondary
   deleting thunk, `PoolRecord` vector disposal, and 32-bit SAR-by-3 vector
   reserve calculation (`source-2220`, `source-2227`, `source-2231`,
   `source-2238`).
5. **`decode_worker/`** (`integrated`): `DecodeWorkerThread` deleting destructor
   and unified `0x6FC8`-byte `AudioDecoder` lifecycle (`create_audio_decoder`,
   `reset_format_state`, `get_name_buffers`) (`source-2221`, `source-2232`,
   `source-2235`, `source-2240`).
6. **`network/`** (`integrated`): `WsNetworkCloudStorage` and `WsNetworkHTTP`
   constructors reusing `InlineNarrowText` and `VectorHeader32`
   (`source-2237`, `source-2241`).
7. **`vehicle/`** (`scaffold`): verified `elPhysBody` offsets and velocity
   accessor RVAs ready for steered wheel transforms and rigid-body contact
   integration.
8. **Conventions for new Tier-3 targets:** reuse types from `common/types.hpp`,
   prioritize first-party `ga*` / `el*` / `ws*` code over third-party libraries
   (Bullet, Lua, MSVC STL, mpg123), and require genuine `original_*` oracle
   comparisons (no `LIMIT:` / C++-only assertions).
