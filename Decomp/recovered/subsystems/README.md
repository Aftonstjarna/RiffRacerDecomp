# Integrated Tier-3 Subsystem Recovery

This library consolidates behavioral C++17 recovery into buildable, linked
subsystems sharing canonical types in [`common/types.hpp`](common/types.hpp),
rather than keeping isolated per-function batches.

## Build and test

```sh
make -C Decomp/recovered test-subsystems
```

Builds `libsubsystems.a` and runs `test-trackgen`, `test-render`, `test-vfs`,
`test-resource`, `test-decode-worker`, `test-network`, `test-vehicle`, `test-ui`,
and `test-input-font` with `-std=c++17 -O2 -Wall -Wextra -Wpedantic -Werror`.

## Subsystems

1. **`trackgen/`** (`integrated`): consolidates `gaAudioAnalysis` stages
   (`analysis_volume`, `feature_matrix`, `rhythm`, `sbic_sections`, and
   `volume_bars`) and deduplicates `snap_sections_to_bars` and
   `measure_section_loudness`.
2. **`render/`** (`integrated`): consolidates `elMatrix.scaleBy`, `wsShader`
   ctors/dtor (`base`, `glass`, `normalmapped`, `shadowdraw`, `carlights`,
   `carglass`, `sea`), parameter lookup, slot selection, manager release,
   slot12 notify, shader boolean callback, device handle select, and device
   lifecycle (`destroy`, `defaults`, texture cache, pending targets).
3. **`vfs/`** (`integrated`): linked VFS record disposal chain
   (`dispose_record -> release_storage -> inflate_end`), directory record
   construct, 8 archive index/mount/reader helpers (`source-1611`..`source-2222`),
   and full `SaveDevice` lifecycle (`construct`, `close`, `size`, `destruct`,
   `dispose`, `read`, `write`).
4. **`resource/`** (`integrated`): `ResourceInstance` destructor and secondary
   deleting thunk, `PoolRecord` vector disposal, 32-bit SAR-by-3 vector reserve
   (`source-2220`, `source-2227`, `source-2231`, `source-2238`),
   `construct_worker_global_record`, `resize_reference_vector`,
   `remove_worker_slot`, `acquire_table_resource`,
   `release_resource_reference`, `release_virtual_base_reference_slot`,
   `acquire_owner_handle5c`, and `acquire_owner_slot58`.
5. **`decode_worker/`** (`integrated`): `DecodeWorkerThread` deleting destructor
   and unified `0x6FC8`-byte `AudioDecoder` lifecycle (`create_audio_decoder`,
   `reset_format_state`, `get_name_buffers`, `update_name_state`,
   `audio_unavailable_callback`) (`source-2221`, `source-2232`, `source-2235`,
   `source-2240`).
6. **`network/`** (`integrated`): `WsNetworkCloudStorage` and `WsNetworkHTTP`
   constructors reusing `InlineNarrowText` and `VectorHeader32`
   (`source-2237`, `source-2241`).
7. **`vehicle/`** (`integrated`): complete `PHYSICS-RECOVERY.md` integration —
   `elPhysBody` / `btRigidBody` velocity/force/torque/inertia accessors,
   `Spring`, pedals, pace, lane count, input state machine, drive, skid, yaw
   damping, suspension, combined tire forces, steered wheel frames, and
   `apply_four_wheel_forces`.
8. **`ui/`** (`integrated`): consolidates 13 oracle-verified UI routines
   (`anchor_coordinates`, `update_layout`, `set_sprite_frame`, `set_focus_id`,
   `item_set_scale`, `set_visual_colour`, `forward_text_colour`, `assign_handle`,
   `update_visual_handle_{1c,18}`, `set_sprite_handle_13c`, `append_owned_record`,
   and `ensure_record20_spare`, `source-1586`..`source-2245`).
9. **`input_font/`** (`integrated`): consolidates `get_input_pointer`,
   `deactivate_input`, `get_controller_indexed_float`, `lookup_font_glyph`,
   `measure_utf16_advance`, and `unicode_scalar_cp1252_map`.
10. **Conventions for new Tier-3 targets:** reuse types from `common/types.hpp`,
    prioritize first-party `ga*` / `el*` / `ws*` code over third-party libraries
    (Bullet, Lua, MSVC STL, mpg123), and require genuine `original_*` /
    verified disassembly evidence (no `LIMIT:` / C++-only assertions).
