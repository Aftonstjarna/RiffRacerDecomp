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
`test-input-font`, `test-worker`, and `test-core` with `-std=c++17 -O2 -Wall -Wextra -Wpedantic -Werror`.

## Subsystems

1. **`trackgen/`** (`integrated`): consolidates `gaAudioAnalysis` stages
   (`analysis_volume`, `feature_matrix`, `rhythm`, `sbic_sections`, and
   `volume_bars`) and deduplicates `snap_sections_to_bars` and
   `measure_section_loudness`.
2. **`render/`** (`integrated`): consolidates `elMatrix.scaleBy`, `wsShader`
   ctors/dtor (`base`, `basic2d`, `drift`, `drawprim`, `depthwrite`, `fxaa`,
   `decal`, `carpaint`, `shadowgen`, `debug`, `glass`, `normalmapped`,
   `shadowdraw`, `carlights`, `carglass`, `sea`, plus inlined `rearview` and
   `carlivery`), common parameter binding (`bind_shader_common_parameters`;
   `shader_common_parameters.S`), parameter lookup, slot
   selection, manager release, slot12 notify, shader boolean callback and
   registration (`register_shader_boolean_callback`; `shader_boolean_register.S`,
   `shader_basic2d_ctor.S`, `shader_drift_ctor.S`, `shader_drawprim_ctor.S`,
   `shader_depthwrite_ctor.S`, `shader_fxaa_ctor.S`,
   `shader_global_resource_construct.S`, `shader_camera_environment_set.S`,
   `shader_skin_matrix_array_set.S`, `shader_material_diffuse_set.S`; completes
   all non-limit individual `wsShader` constructors and registration routines in
   `Decomp/native/shader_*.S`), device handle select, device
   lifecycle (`destroy`, `defaults`, texture cache, pending targets,
   `restore_graphics_device`, `update_device_sampler_bias`; `device_restore.S`,
   `device_sampler_bias_update.S`), query
   create/release (`source-31`, `source-94`), presentation parameters & minimum
   caps (`source-198`, `source-406`), window frame, secondary window, message
   pump, window handles cleanup, window mode, and window dispatch (`source-46`,
   `source-166`, `source-245`, `window_handles_cleanup.S`, `window_mode.S`,
   `window_dispatch.S`; completes all `Decomp/native/window_*.S` routines),
   registered listener removal (`remove_registered_graphics_listener`;
   `remove_registered.S`), graphics settings load/save & command-line options
   (`load_graphics_settings`, `save_graphics_settings`,
   `apply_graphics_command_line_options`; `load_graphics.S`, `save_graphics.S`,
   `graphics_options.S`), graphics error/startup messaging
   (`format_graphics_error_code`, `format_graphics_error_message`,
   `construct_cp1252_wide_string`, `show_graphics_startup_wide_message`;
   `error_code_narrow_construct.S`, `graphics_error_message.S`,
   `cp1252_wide_construct.S`, `graphics_startup_wide_message.S`),
   colour/effect/aux-A/aux-B render target creation and 23-slot render-target
   dimension initialization (`create_colour_targets`, `create_effect_target`,
   `create_aux_target_a`, `create_aux_target_b`,
   `initialize_render_target_dimensions`; `colour_targets.S`,
   `effect_target.S`, `aux_target_a.S`, `aux_target_b.S`,
   `render_target_dimensions_initialize.S`), viewport/aspect fitting, display
   mode enumeration, frame-interval measurement, and BMP screenshot capture
   (`floor_float`, `fit_dimensions`, `set_viewport_size`,
   `enumerate_display_modes`, `measure_graphics_frame_interval`,
   `write_screenshot_capture`; `source-1887`, `floor_float.S`,
   `fit_dimensions.S`, `viewport_size.S`, `display_modes.S`,
   `graphics_frame_interval.S`, `screenshot_capture_write.S`; completes
   `floor-*`), scratch buffer allocate/release (`source-63`,
   `source-298`), graphics entry release/release-all (`source-293`,
   `source-294`), graphics entry range destroy (`destroy_graphics_range_{430,434,438}`,
   `graphics_range_destroy_{430,434,438}.S`), graphics table disposal
   (`dispose_graphics_table_{42c,430,434,438}`,
   `graphics_table_dispose_{42c,430,434,438}.S`), shutdown buffer records
   destroy (`destroy_shutdown_buffer_records`,
   `shutdown_buffer_records_destroy.S`), and full `wsGraphics` shutdown
   (`shutdown_graphics`, `graphics_shutdown.S`; completes
   `graphics_range_destroy_*` and `graphics_table_dispose_*`), `Record48` zero-copy
   construct, copy-retain, range copy-retain, and partial default-construct
   (`source-420`, `source-452`, `source-917`, `source-1311`; completes
   `record48-*`), `Record24` growth-capacity, storage allocate, range copy,
   GCD-cycle rotate, alias-aware append, vector reallocate, ensure-spare, and
   range-insert (`source-374`, `source-375`, `source-424`, `source-445`,
   `source-1888`, `reallocate_record24_vector`, `ensure_record24_spare`,
   `insert_record24_range`; `record24_reallocate.S`, `record24_ensure_spare.S`,
   `record24_insert_range.S`; completes `record24-*` and all
   `Decomp/native/record24_*.S` routines), `Record28` range erase (`source-376`;
   completes `record28-*`), `Record44` field range copy (`source-392`; completes
   `record44-*`), graphics slot16/record68 copy-construct, range copy, and
   vector allocate (`source-567`, `source-568`, `source-2160`, `source-2161`,
   `source-2163`; completes `record68-*`), `wsGraphics` startup, manager lock
   initialization, capabilities probe, 33-entry vertex declarations, device
   creation with 1280x720 fallback retry, device-lost release, shader pair
   creation, 225-pair shader setup orchestration, 256-slot shader table
   finalization & tail replication/overrides, async texture resource flush,
   EADB 3D model asset setup, and the main `wsGraphics` render-thread frame loop
   (`initialize_graphics_manager_lock`, `create_shader_pair`,
   `get_shader_setup_descriptor`, `setup_shaders`,
   `bind_shader_common_parameters`, `init_rear_view_shader`,
   `init_car_livery_shader`, `get_shader_finalize_descriptor`,
   `get_shader_finalize_override`, `finalize_shaders`,
   `probe_graphics_capabilities`, `create_vertex_declarations`,
   `create_graphics_device`, `release_graphics_device`, `startup_graphics`,
   `flush_texture_resource_manager`, `setup_eadb_model`,
   `run_application_frame`; `graphics_lock_initialize.S`, `shader_pair_create.S`,
   `shader_setup.S`, `shader_common_parameters.S`, `shader_finalize.S`,
   `graphics_capabilities.S`, `vertex_declarations.S`,
   `device_create.S`, `device_release.S`, `graphics_startup.S`,
   `resource_manager_flush.S`, `eadb_setup.S`, `application_frame.S`; completes
   all non-EH `Decomp/native/shader_*.S` routines, all
   `Decomp/native/{graphics,device,vertex,eadb,application}_*.S` routines,
   and all 21 `FRAME.md` routines), and model-viewer
   transform & overlay/bone/controller update (`update_model_viewer_transform`,
   `update_model_viewer_overlay`; `source-2043`, `model_viewer_overlay_text.S`;
   completes all `Decomp/native/model_*.S` routines).
3. **`vfs/`** (`integrated`): linked VFS record disposal chain
   (`dispose_record -> release_storage -> inflate_end`), directory record
   construct, narrow path slash normalization (`normalize_narrow_path_slashes`,
   `source-606`), `VfsDirectoryRecord` vector growth/reallocate/ensure-spare/
   append/insert/move/destroy/rotate and wide-string 16-byte buffer swap
   (`select_directory_record_growth_capacity`, `swap_16_bytes_u16`,
   `swap_wide_string_buffers`, `destroy_directory_records`,
   `move_directory_records`, `rotate_directory_records`,
   `reallocate_directory_record_vector`, `ensure_directory_record_vector_spare`,
   `append_directory_record`, `insert_directory_record`; `source-1627`,
   `source-1664`, `source-1686`, `source-1701`, `source-2226` plus
   `Decomp/native/vfs_directory_record_insert.S`,
   `wide_entry_destroy_elements.S`, `wide_entry_move_elements.S`, and
   `wide_string_swap.S`; completes `wide-entry-*`), 11 archive
   index/mount/reader/member/buffered-I/O helpers (`source-1611`..`source-2222`
   plus `reallocate_archive_member_vector`, `archive_buffer_refill`, and
   `archive_buffered_read` from `archive_member_clone.S`,
   `archive_buffer_refill.S`, and `archive_buffered_read.S`; completes all
   `Decomp/native/archive_*.S` routines), and full `SaveDevice` lifecycle,
   path, and file operations (`construct`, `close`, `size`, `destruct`,
   `dispose`, `read`, `write`, `exists`, `create`, `open`, `delete`,
   `set_name`, `refresh`; `source-38`, `source-2228`..`source-2230`, plus
   `save_device_exists.S`, `save_device_create.S`, `save_device_open.S`,
   `save_device_delete.S`, `save_device_set_name.S`, and
   `save_device_refresh.S`; completes `save-*` and all
   `Decomp/native/save_device_*.S` routines), plus wide path composition,
   packfile directory discovery, secondary packfile mounting, and per-frame
   operation queue ticking (`path_compose`, `append_terminated_wide_and_move`,
   `vfs_directory_path_construct`, `vfs_directory_discover`,
   `vfs_secondary_loader`, `vfs_update_operation_queue`; `path_compose.S`,
   `wide_string_assign_terminated_561f40.S`, `vfs_directory_path_construct.S`,
   `vfs_directory_discover.S`, `vfs_secondary_loader.S`, and
   `fast_vector_erase.S`; completes all `Decomp/native/vfs_*.S` routines).
4. **`resource/`** (`integrated`): `ResourceInstance` & `ResourceBase`
   lifecycle, `ResourceManager` construction/singletons/insertion/removal/name-pool/index/bitmap/record24
   helpers (`source-42`..`source-2238` plus `construct_resource_manager`,
   `get_texture_resource_manager`, `get_manager_resource_singleton_ec`,
   `get_pool_resource_singleton_f4`, `get_resource_singleton_d8`,
   `get_instance_resource_manager`, `get_resource_singleton_400`,
   `get_resource_singleton_e4`, `get_model_resource_manager`,
   `get_animation_resource_manager`, `get_resource_singleton_d0`,
   `remove_resource_handle`, `insert_instance_resource_name`,
   `normalize_instance_resource_name`, `normalize_model_resource_name`,
   `construct_model_resource_name_handle`,
   `construct_animation_resource_name_handle`, `resize_pool_record_vector`,
   `construct_resource_object`, `construct_resource_auxiliary`,
   `initialize_resource_record`, `create_resource_record`,
   `release_pointer_slot`, `zero_construct_pointer_slot`,
   `ensure_resource_pointer_vector_spare`,
   `zero_initialize_pointer_slot_range`, `initialize_resource_core`, and
   `load_script_resource` from
   `Decomp/native/resource_manager_construct.S`, `resource_manager_get.S`,
   `worker_manager_singleton_get.S`, `worker_resource_pool_get.S`,
   `worker_resource_singleton_58_get.S`,
   `worker_resource_singleton_58_f8_get.S`,
   `worker_resource_singleton_417300_get.S`,
   `worker_resource_singleton_e4_get.S`, `worker_model_resource_get.S`,
   `worker_animation_resource_singleton_get.S`,
   `worker_resource_singleton_d0_get.S`, `resource_handle_remove.S`,
   `pointer_slot_release.S`, `pointer_slot_zero_construct.S`,
   `resource_pointer_vector_ensure_spare.S`,
   `pointer_slot_range_zero_initialize.S`, `resource_initialize_core.S`,
   `script_resource_load.S`,
   `resource_name_insert.S`, `resource_name_normalize.S`,
   `resource_name_normalize_worker.S`, `resource_name_handle_construct.S`,
   `resource_name_construct_418790.S`, `resource_pointer_vector_reallocate.S`,
   `resource_object_construct.S`, `resource_auxiliary_construct.S`,
   `resource_record_initialize.S`, and `resource_record_create.S`; completes all
   10 `Decomp/native` `ResourceManager` singleton getters and all
   `Decomp/native/{resource,pointer,script_resource}_*.S` routines),
   `construct_worker_global_record`, `resize_reference_vector`,
   `remove_worker_slot`, `acquire_table_resource`,
   `release_resource_reference`, `release_virtual_base_reference_slot`,
   `acquire_owner_handle5c`, `acquire_owner_slot58`, `cleanup_request_resources`,
   `copy_request_record40_range`, `reallocate_request_resource_vector`,
   `ensure_request_resource_vector_spare` (completes `request-*`),
   `copy_record20_range`, `reallocate_record20_vector`,
   `ensure_record20_spare`, `append_record20` (completes `record20-*`),
   `assign_owner_slot214`, `find_terminal_slot_vector`,
   `remove_reference_slot_tail`, `assign_reference_slot_range` (completes
   `reference-*`), and `copy_retain_pointer_slot_range`.
5. **`decode_worker/`** (`integrated`): `DecodeWorkerThread`
   (`construct_decode_worker`, `cleanup_decode_worker`,
   `scalar_deleting_destructor`, `decode_request_prepare`,
   `decode_worker_dispatch`), in-memory MP3 + ID3 and Ogg Vorbis + ping-pong
   resample decode pipelines, FLAC wrapper channel-0 PCM conversion slice
   (`flac_channel_zero`, VA `0x4f91f0..0x4f9212`, `Decomp/recovered/flac-pcm/`),
   plus Ogg page header stream ID accessor (`decode_mp3_buffer`,
   `decode_ogg_vorbis_buffer`, `flac_channel_zero`,
   `page_header_stream_id_le32`), unified `0x6FC8`-byte `AudioDecoder`
   lifecycle (`create_audio_decoder`, `reset_format_state`,
   `get_name_buffers`, `update_name_state`, `clear_decoder_metadata`,
   `audio_unavailable_callback`, `audio_decoder_reset_buffers`,
   `audio_decoder_reset_stream`, `audio_decoder_reset_state`,
   `audio_decoder_close_reset`; completes all `Decomp/native/audio_decoder_*.S`
   routines), sample-rate/configuration/callback-table/synthesis-window/coefficient-row
   initialization (`audio_sample_rate_index`, `audio_configuration_select`,
   `audio_callback_table_contains`, `audio_selected_callback_validate`,
   `audio_decoder_init_callback_table`, `audio_synthesis_window_initialize`,
   `audio_coefficient_row_generate`, `audio_coefficient_rows_initialize`),
   `AudioStorage` resize (`audio_storage_resize`), complete
   `AudioRecord32` and `AudioRecord36` metadata-array lifecycles
   (`audio_record32_{dispose_buffers,array_clear,append,remove_last}`,
   `audio_record36_{dispose_buffers,array_clear,append,remove_last}`; completes
   all `Decomp/native/audio_record{32,36}_*.S` routines), output buffer
   packing and flag-selected sizing (`buffer_pack_high_three_bytes`,
   `audio_flag_selected_product`; `source-914`, `source-916`, completes
   `buffer-*`), audio memory seek/read callbacks, stream
   commit/query/read-exact/shift/append/backend-reset, buffered/callback
   backend init and select (`audio_buffered_backend_initialize`,
   `audio_callback_backend_select`), complete chunk-buffer cache, append,
   commit, position, and range-read lifecycle (`audio_buffer_dispose_cached`,
   `audio_buffer_rebalance_cache`, `audio_buffer_reset`,
   `audio_buffer_append`, `audio_buffer_commit_consumed`,
   `audio_buffer_adjust_position`, `audio_buffer_advance_position`,
   `audio_buffer_read_range`, `audio_buffered_read_exact_callback`; completes
   all `Decomp/native/audio_buffer_*.S` routines), audio
   input read dispatch & accumulating read loop (`audio_input_read_dispatch`,
   `audio_input_read_loop`), bitstream 16-bit reader (`audio_bitstream_read16`),
   frame header plausibility/compatibility (`audio_frame_header_plausible`,
   `audio_frame_headers_compatible`), buffered frame reuse
   (`audio_frame_reuse_buffered`), unity array initialization
   (`audio_unity_arrays_initialize`), even-entry index compaction
   (`audio_index_compact_even`), stereo bridge, and Q15 resample phase & output
   count (`audio_resample_phase_at_count`, `audio_resample_output_count`,
   `source-246`..`source-2240` including `source-728`, plus reviewed
   `Decomp/native/audio_*.S`, `Decomp/native/page_*.S`, and
   `Decomp/native/decode_*.S`; completes the `audio-*`, `buffer-*`, and
   `page-*` batch clusters as well as all `Decomp/native/audio_*.S`,
   `Decomp/native/page_*.S`, and non-EH `Decomp/native/decode_*.S` routines).
6. **`network/`** (`integrated`): `WsNetworkCloudStorage`, `WsNetworkHTTP`,
   `HttpConnection` reset, HTTP response string erase / request header append /
   prefix string construct (`construct_http_string_prefix`), HTTP/1.1 GET/POST
   request builder and response parser with 3xx redirect handling
   (`build_and_send_http_request`, `parse_http_response`), cloud device select,
   `ApplicationService` ctor, the four `startup_objects.S` singletons, network
   parse-open singleton bootstrap and service getters
   (`open_network_parse_services`, `get_network_service_secondary_interface`,
   `get_network_service_singleton`), typed JSON string accessor
   (`read_json_typed_string` / `read_json_typed_value32`), and `0x390`-byte
   service lifetime constructor, config read, destructor, scalar deleting
   destructor, secondary-interface `+0x10`/`+0x14` adjuster thunks, global
   singleton initializer, and `+0x16c`/`+0x26c` secondary-interface offset
   accessors (`construct_lifetime_service`, `read_lifetime_config`,
   `destruct_lifetime_service`, `dispose_lifetime_service`,
   `dispose_lifetime_service_from_secondary16`,
   `dispose_lifetime_service_from_secondary20`,
   `ensure_lifetime_service_singleton`, `get_secondary_interface_offset_16c`,
   `get_secondary_interface_offset_26c`; `source-1680`..`source-2241` plus
   `startup_objects.S`, `http_string_prefix_construct.S`,
   `http_request_build.S`, `http_response_parse.S`, `network_parse_open.S`,
   `json_typed_accessor.S`, `lifetime_config_read.S`, `lifetime_construct.S`,
   `lifetime_destruct.S`, `lifetime_dispose.S`, `lifetime_adjust16.S`,
   `lifetime_adjust20.S`, `lifetime_initialize_global.S`,
   `secondary_interface_offset_16c_get.S`, and
   `secondary_interface_offset_26c_get.S`; completes all
   `Decomp/native/http_*.S`, `network_*.S`, `json_*.S`, `lifetime_*.S`, and
   `secondary_*.S` routines).
7. **`vehicle/`** (`integrated`): complete `PHYSICS-RECOVERY.md` integration —
   `elPhysBody` / `btRigidBody` velocity/force/torque/inertia accessors,
   `Spring`, pedals, pace, lane count, input state machine, drive, skid, yaw
   damping, suspension, combined tire forces, steered wheel frames, and
   `apply_four_wheel_forces`, plus consolidated rigid-body impulse,
   construction, allocation-release, and basis/transform helpers
   (`construct_vector3_from_refs`, `construct_matrix48_from_refs`,
   `extract_matrix48_column`, `copy_matrix64`, `affine48_to_matrix64`,
   `vector3_dot_sse`, `initialize_matrix48_basis`, `initialize_matrix64_basis`,
   `release_physics_allocation`, `initialize_body_construction_record`,
   `accumulate_scaled_matrix_vector`, `accumulate_body_vector_pair`,
   `construct_matrix3x4_identity`, `initialize_matrix3x4_identity`,
   `normalize_vector3`, `matrix48_row_pointer`,
   `build_matrix_basis_from_vectors`, `copy_matrix48_storage`, and
   `matrix48_absolute`; `Decomp/native/physics_allocation_release.S`,
   `vector3_normalize.S`, `matrix_row_pointer.S`,
   `matrix_basis_from_vectors.S`, `matrix3_absolute.S`, and
   `source-384`..`source-1348`; completes `body-*`, `affine48-*`, `matrix-*`,
   `matrix3-*`, `matrix48-*`, `matrix64-*`, and `vector3-*` batch clusters plus
   all `Decomp/native/{matrix,matrix3,matrix48,matrix64,vector3}_*.S` routines).
8. **`ui/`** (`integrated`): consolidates 32 UI, screen-focus, sprite-record,
   named-record, and viewport routines (`anchor_coordinates`, `update_layout`,
   `set_sprite_frame`, `set_focus_id`, `find_focused_item`,
   `screen_set_focus_id`, `item_set_scale`, `set_visual_colour`,
   `forward_text_colour`, `assign_handle`, `update_visual_handle_{1c,18}`,
   `set_sprite_handle_{134,138,13c}` / `set_item_handle_{134,138,13c}`,
   `update_item_property`, `construct_ui_item`, `create_sprite`,
   `create_button_sprite`, `apply_sprite_definition`, `set_sprite_definition`,
   `item_set_as_menu_item`, `item_set_colour`, `item_set_text`,
   `named_record_narrow_data`, `append_owned_record`, `ensure_record20_spare`,
   `release_sprite_record_range`, `copy_sprite_record_range`,
   `reserve_sprite_records`, `ensure_content_vector_spare` /
   `ensure_pointer_vector32_spare`, and `viewport_add_content`;
   `source-1586`..`source-2245` plus `Decomp/native/ui_sprite_set_handle_134.S`,
   `ui_sprite_set_handle_138.S`, `ui_sprite_update_property.S`,
   `ui_sprite_construct.S`, `ui_sprite_create.S`, `ui_create_button_sprite.S`,
   `ui_sprite_definition_apply.S`, `ui_item_set_colour.S`,
   `screen_find_focused_item.S`, `screen_set_focus_id.S`,
   `ui_sprite_set_definition.S`, `ui_item_set_as_menu_item.S`,
   `named_record_narrow_data.S`, and `ui_item_text_setter.S`; completes all
   `Decomp/native/ui_*.S`, `screen_*.S`, and `named_*.S` routines).
9. **`input_font/`** (`integrated`): consolidates `get_input_pointer`,
   `update_input_pointer`, `deactivate_input`, `get_controller_indexed_float`,
   `update_controller_state`, `lookup_font_glyph`, `measure_utf16_advance`, and
   `unicode_scalar_cp1252_map` (`source-1548`..`source-1857` plus
   `Decomp/native/controller_indexed_float_get.S`, `controller_state_update.S`,
   and `input_pointer_update.S`; completes all
   `Decomp/native/{controller,input,font,unicode}_*.S` routines).
10. **`worker/`** (`integrated`): consolidates 97 first-party worker thread
    lifecycle, secondary thread setup, wide service error action, application/
    embedded/state construction, singleton setup, main application-worker loop
    and stop orchestration, top-level PE & WinMain application entrypoints
    (mutex/QPF/COM/command-line/stage/graphics/worker loop/ordered shutdown),
    resource path/table initialization, resource
    handle & parameter/async state-machine update, request handoff, frame step,
    active-frame update & buffer reset, deferred queue processing,
    slot/record/reference lifecycle, queue dispatch, cleanup, worker-view
    lifecycle/resource-construction/initialization/storage/introsort,
    byte-vector growth/append/reallocation, narrow-string helpers, 12-byte
    record initialization/copy-construct/destruction/range-copy/growth/
    reallocation/append, nested 12-byte vector/pair helpers, pooled
    pair/pointer/quad vector helpers, fixed-stride opaque record
    (32/40/56/64/84-byte) range-transfer, vector-reallocation, and 4-bucket
    bank reservation routines, and the request buffer/resource/resize/cleanup/
    opcode-0..7 dispatch & primary/secondary display-request transaction pipeline
    (`worker_dispatch`, `destroy_worker_thread`, `delete_worker_thread`,
    `start_worker_thread`, `create_application_worker`,
    `create_secondary_worker_thread`, `show_worker_wide_service_error`,
    `construct_application_worker_object`,
    `initialize_application_worker_singleton`, `stop_application_worker`,
    `initialize_worker_resource_paths`, `initialize_worker_resources`,
    `run_application_worker`, `construct_worker_state`,
    `construct_worker_embedded`, `construct_resource_name_handle`,
    `set_worker_resource_handle`, `update_worker_resource_states`,
    `update_worker_resource_parameter`, `worker_request`, `worker_frame_step`,
    `worker_frame_update`, `worker_frame_reset_buffers`,
    `destroy_worker_queue_record40_range`, `process_worker_queue`,
    `clear_record_range`, `reset_worker_slot`,
    `clear_reference_range`, `reset_worker_record`, `dispatch_queue_record`,
    `collect_slot`, `flush_slot`, `prepare_cleanup`, `stop_cleanup`,
    `construct_worker_view`, `construct_worker_view_resource`,
    `release_worker_view`, `initialize_worker_view_owner`,
    `copy_worker_view_pointer_range`, `destroy_worker_view_pointer_range`,
    `reallocate_worker_view_pointer_vector`,
    `release_worker_view_pointer_vector_storage`, `worker_view_pivot_order`,
    `worker_view_heap_push`, `worker_view_heap_sift`,
    `worker_view_heap_prepare`, `worker_view_heap_finish`,
    `worker_view_pointer_small_sort`, `worker_view_pointer_sort`,
    `reallocate_worker_byte_vector`, `ensure_worker_byte_vector_spare`,
    `append_worker_byte_vector`, `construct_worker_empty_string`,
    `compose_worker_string`, `replace_worker_narrow_range`,
    `copy_construct_worker_record12_range`, `destroy_worker_record12`,
    `destroy_worker_record12_range`, `reallocate_worker_record12_vector`,
    `copy_construct_worker_pair_range`, `reallocate_worker_pair_vector`,
    `construct_worker_pair_vector`, `ensure_worker_pointer_vector_spare`,
    `append_worker_pointer_vector`, `reserve_worker_quad_vectors`,
    `copy_worker_record32_range`, `transfer_worker_record40_range`,
    `transfer_worker_record56_range`, `construct_worker_record64_range`,
    `move_worker_record84_range`, `reallocate_worker_record32_vector`,
    `reallocate_worker_record40_vector`, `reallocate_worker_record56_vector`,
    `reallocate_worker_record64_vector`, `reallocate_worker_record84_vector`,
    `reserve_worker_record_vectors`, `record12_default_initialize`,
    `record12_zero_initialize`, `copy_assign_record12_range`,
    `copy_construct_record12_range`, `copy_record12_range`,
    `select_record12_growth_capacity`, `reallocate_opaque_record12_vector`,
    `ensure_opaque_record12_vector_spare`, `append_opaque_record12`,
    `assign_nested_vector12_range`, `copy_nested_record12_pair`,
    `reallocate_request_record68_vector`, `ensure_request_buffers_capacity`,
    `prepare_request_resources`, `resize_request_resources`,
    `cleanup_request_aux_targets`, `dispatch_worker_request`,
    `handle_display_request_case2`, `handle_display_request_case3`, `exe_entry`,
    and `run_application_entry`;
    `source-237`..`source-2223` plus
    `Decomp/native/worker_record64_reallocate.S`,
    `worker_reserve_record_vectors.S`, `worker_pair_copy_construct_range.S`,
    `worker_pair_vector_construct.S`, `worker_pointer_ensure_spare.S`,
    `worker_pointer_vector_append.S`, `worker_quad_vector_reserve.S`,
    `worker_resource_parameter_update.S`, `worker_view_initialize.S`,
    `application_worker_construct.S`,
    `application_worker_initialize_singleton.S`, `application_worker_stop.S`,
    `worker_frame_step.S`, `worker_queue.S`, `worker_thread_create_b.S`,
    `worker_wide_service_action.S`, `record12_vector_append.S`,
    `record68_reallocate.S`, `request_buffers_ensure_capacity.S`,
    `request_resource_prepare.S`, `resize_resources.S`, `request_cleanup.S`,
    `request_dispatch.S`, `request_case2.S`, `request_case3.S`, `exe_entry.S`,
    `application_entry.S`, `worker_record12_copy_construct_range.S`,
    `worker_view_pointer_sort.S`, `worker_view_resource_construct.S`,
    `worker_resource_initialize.S`, `worker_initialize_resources.S`,
    `worker_frame_update.S`, `application_worker.S`, and
    `narrow_record40_range_destroy.S`; completes all
    `Decomp/native/worker_*.S`, `application_worker*.S`, `record12_*.S`,
    `record68_*.S`, `request_*.S`, and `exe_*.S` routines,
    `narrow_record40_range_destroy.S`, `nested-*`, and all
    5 worker record vector reallocators).
11. **`core/`** (`integrated`): consolidates 65 first-party byte/UTF-16 buffer,
    variadic formatting (`narrow_format_variadic` / `narrow_format_vlist`), and
    big-endian stream utilities, fixed-stride opaque record
    copy/assign/init/compare/reallocate/growth routines, 16-bit and 32-bit
    vector storage/growth/append/resize/copy-assign/cleanup lifecycle and
    `vectorfast<T>` length-guard helpers, fixed-stride pool allocation, global
    512 MiB arena initialization & initial-block setup, 32-byte pool table
    initialization & chain bitmap marking, 128 KiB string pool
    allocation/commit/coalescing release, locked allocator statistics snapshots,
    three-pointer record disposal, pointer-stack recycling, stateful PRNG
    integer/sign/unit/range helpers, scalar float abs and precise double-backed
    `cos`/`sin`/`pow`/`sqrt` bridges, shared no-op/zero/identity leaf thunks,
    and nested-descriptor/handle/pointer-range/object predicates
    (`byte_range_compare`, `byte_range_transform_callback`,
    `byte_widen_terminated`, `utf16_terminated_length`, `narrow_format_variadic`
    (`narrow_format_vlist` / `narrow_format_variadic_with_hooks`),
    `record40_copy_assign`,
    `record40_range_copy`, `record40_vector_reallocate`,
    `copy_record520_range`, `construct_record520_range`,
    `copy_record513_range`, `copy_record36_range`, `record32_index_reference`,
    `zero_initialize_block64`, `record16_range_copy`,
    `initialize_four_record20`, `initialize_record52`, `record56_float44_less`,
    `record88_copy_construct`, `record6_capacity_growth`,
    `u32_vector_growth_capacity`, `fast_vector_ensure_one_spare`,
    `fixed_stride_pool_allocate`, `allocator_statistics_snapshot`,
    `dispose_three_pointer_record`, `recycle_record_pointer_stack`,
    `random_range_inclusive`, `random_sign_float`, `random_unit_float`,
    `random_range_float`, `abs_float`, `float_cos_precise_bridge`,
    `float_sin_precise_bridge`, `float_pow_precise_bridge`, `sqrt_float_bridge`,
    `shared_noop_ret`, `shared_noop_pop4`, `shared_zero_return`,
    `shared_return_ecx`, `object_flags_channel_enabled`,
    `object_field78_present`, `handle_record_flag10_present`,
    `nested_primary_record_count`, `nested_record_count`,
    `nested_resource44_count`, `pointer_range_has_state_six_or_seven`,
    `stream_append_u16_be`, `arena_build_initial_block`,
    `arena_initialize_once`, `pool32_table_initialize`,
    `pool32_chain_set_bitmap`, `pool_block_commit`, `pool_string_allocate`,
    `pool_slot_release`, `u16_vector_reallocate`, `u16_vector_ensure_spare`,
    `u16_vector_append_one`, `u16_vector_resize`, `u32_allocate`,
    `u32_vector_reallocate`, `u32_vector_initialize_capacity`,
    `u32_range_memmove_end`, `u32_vector_copy_assign`,
    `u32_vector_cleanup_element`, and `u32_vector_range_cleanup`;
    `source-419`..`source-2225` (including `source-713`, `source-764`,
    `source-1056`, `source-1873`, `source-1874`, `source-1876`, and
    `source-1889`) plus
    `abs_float.S`, `arena_build_initial_block.S`, `arena_initialize_once.S`,
    `float_cos_precise_bridge.S`, `float_pow_precise_bridge.S`,
    `float_sin_precise_bridge.S`, `handle_record_flag10_present.S`,
    `narrow_format_variadic.S`,
    `nested_primary_record_count.S`, `nested_record_count.S`,
    `nested_resource44_count.S`, `object_field78_present.S`,
    `pool32_table_initialize.S`, `pool32_chain_set_bitmap.S`,
    `pool_block_commit.S`, `pool_string_allocate.S`, `pool_slot_release.S`,
    `random_range_float.S`, `random_sign_float.S`, `random_unit_float.S`,
    `record40_vector_reallocate.S`, `record56_float44_less.S`,
    `record6_capacity_growth.S`, `shared_noop_pop4.S`, `shared_noop_ret.S`,
    `shared_return_ecx.S`, `shared_zero_return.S`, `sqrt_float_bridge.S`,
    `u16_vector_append_one.S`, `u16_vector_ensure_spare.S`,
    `u16_vector_range_insert_41c300.S`, `u16_vector_reallocate.S`,
    `u32_allocate.S`, `u32_range_memmove_end.S`,
    `u32_vector_cleanup_element.S`, `u32_vector_copy_assign.S`,
    `u32_vector_initialize_capacity.S`, `u32_vector_range_cleanup.S`, and
    `u32_vector_reallocate.S`; completes `byte-*`, `utf16-*`, `record6-*`,
    `record16-*`, `four-*`, `record32-*`, `record36-*`, `record40-*`,
    `record52-*`, `block64-*`, `record88-*`, `record513-*`, `record520-*`,
    `u32-*`, `fast-*`, `fixed-*`, `allocator-*`, `three-*`, `record-*`,
    `random-*`, `float-*`, `object-*`, `pointer-*`, and `stream-*` batch
    clusters plus all
    `Decomp/native/{arena,pool,pool32,u16,u32,nested,handle,object,abs,float,sqrt,random,shared}_*.S`
    routines).
12. **Conventions for new Tier-3 targets:** reuse types from `common/types.hpp`,
    prioritize first-party `ga*` / `el*` / `ws*` code over third-party libraries
    (Bullet, Lua, MSVC STL, mpg123), and require genuine `original_*` /
    verified disassembly evidence (no `LIMIT:` / C++-only assertions).
