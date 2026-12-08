#pragma once
// Integrated Tier-3 behavioral recovery for Riff Racer render/shader/device helpers.
// Tier-3 classification: high_level_unmatched (0 compiler-built matching-byte credit).
//
// Portable C++17 representation derived from Decomp/recovered/render_helpers.{hpp,cpp},
// Decomp/native/{shader_base_destructor,shader_boolean_callback,shader_boolean_register,
//   shader_basic2d_ctor,shader_drawprim_ctor,shader_depthwrite_ctor,shader_drift_ctor,
//   shader_fxaa_ctor,shader_global_resource_construct,shader_camera_environment_set,
//   shader_skin_matrix_array_set,shader_material_diffuse_set,device_indexed_handle_select,
//   graphics_range_destroy_430,graphics_range_destroy_434,graphics_range_destroy_438,
//   graphics_table_dispose_42c,graphics_table_dispose_430,graphics_table_dispose_434,
//   graphics_table_dispose_438,shutdown_buffer_records_destroy,window_handles_cleanup,
//   graphics_shutdown,window_mode,window_dispatch,remove_registered,load_graphics,
//   save_graphics,graphics_options,device_restore,colour_targets,aux_target_b,
//   device_sampler_bias_update,error_code_narrow_construct,floor_float,
//   fit_dimensions,viewport_size,display_modes,effect_target,aux_target_a,
//   graphics_frame_interval,screenshot_capture_write,
//   render_target_dimensions_initialize,graphics_error_message,
//   cp1252_wide_construct,graphics_startup_wide_message,
//   graphics_lock_initialize,shader_pair_create,graphics_capabilities,
//   vertex_declarations,device_create,graphics_startup,
//   model_viewer_overlay_text,device_release,record24_reallocate,
//   record24_ensure_spare,record24_insert_range,resource_manager_flush,
//   eadb_setup,shader_setup,application_frame,shader_common_parameters,
//   shader_finalize}.S,
// and consolidated oracle-verified batches:
//   Shader: source-56, source-60, source-200, source-203, source-249, source-251,
//           source-252, source-253, source-383, source-570
//   Device: source-31, source-94, source-197, source-198, source-218, source-406,
//           source-458, source-586, source-588, source-589
//   Window / Buffer / GraphicsEntry: source-46, source-63, source-166,
//           source-245, source-293, source-294, source-298
//   Graphics Vector / Record48 / ModelViewer / Math: source-452, source-1887,
//           source-2043, source-2160, source-2161, source-2163
//   Graphics Record24/28/44/48/68 Containers: source-374, source-375,
//           source-376, source-392, source-420, source-424, source-445,
//           source-567, source-568, source-917, source-1311, source-1888
#include "../common/types.hpp"
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace rr::recovered::render {

inline constexpr std::uint32_t kWsShaderVtable = 0x009fe7e0u;
inline constexpr std::uint32_t kWsShaderBasic2dVtable = 0x009fe83cu;
inline constexpr std::uint32_t kWsShaderDrawPrimVtable = 0x00a00cd4u;
inline constexpr std::uint32_t kWsShaderShadowDrawVtable = 0x00a013d8u;
inline constexpr std::uint32_t kWsShaderCarLightsVtable = 0x00a0145cu;
inline constexpr std::uint32_t kWsShaderSeaVtable = 0x00a015d0u;
inline constexpr std::uint32_t kWsShaderDepthWriteVtable = 0x00a01638u;
inline constexpr std::uint32_t kWsShaderCarGlassVtable = 0x00a016d8u;
inline constexpr std::uint32_t kWsShaderDriftVtable = 0x00a01734u;
inline constexpr std::uint32_t kWsShaderNormalMappedVtable = 0x00a01808u;
inline constexpr std::uint32_t kWsShaderFxaaVtable = 0x00a01888u;
inline constexpr std::uint32_t kWsShaderGlassVtable = 0x00a01940u;
inline constexpr std::uint32_t kWsShaderCarLiveryVtable = 0x00a0199cu;
inline constexpr std::uint32_t kWsShaderDecalVtable = 0x00a02270u;
inline constexpr std::uint32_t kWsShaderCarPaintVtable = 0x00a02304u;
inline constexpr std::uint32_t kWsShaderShadowGenVtable = 0x00a023b8u;
inline constexpr std::uint32_t kWsShaderDebugVtable = 0x00a02414u;
inline constexpr std::uint32_t kWsShaderRearViewVtable = 0x00a024b4u;

inline constexpr std::uint32_t kDecalProgramIndex = 128u;
inline constexpr std::uint32_t kCarPaintProgramIndex = 140u;
inline constexpr std::uint32_t kCarGlassProgramIndex = 141u;
inline constexpr std::uint32_t kCarLightsProgramIndex = 142u;
inline constexpr std::uint32_t kSeaProgramIndex = 145u;
inline constexpr std::uint32_t kFxaaProgramIndex = 188u;
inline constexpr std::uint32_t kDriftProgramIndex = 0xe0u;
inline constexpr std::uint32_t kShaderBooleanCallbackSlot = 0x14bu;

struct ShaderBase {
    std::uint32_t vtable = 0;
    std::uint32_t unknown_04 = 0;
    std::uint32_t unknown_08 = 0;
    std::uint32_t fields_0c_through_38[12]{};
    std::uint32_t unknown_3c = 0;
    std::uint32_t unknown_40 = 0;
    std::uint32_t field_44 = 0;
    std::uint32_t unknown_48 = 0;
    std::uint32_t unknown_4c = 0;
    std::uint32_t field_50 = 0;
    std::uint32_t field_54 = 0;
};

struct ShaderBooleanState {
    std::uint8_t reserved_00[0x14]{};
    std::uint8_t enabled = 0; // +0x14
};

static_assert(offsetof(ShaderBooleanState, enabled) == 0x14,
              "ShaderBooleanState enabled offset mismatch");

using ShaderBooleanCallbackFn = void (*)(ShaderBooleanState& state,
                                         const std::uint8_t* value);

// Registration descriptor for shader_boolean_register (VA 0x510ee0, global 0xbbd4c0).
struct ShaderBooleanCallbackDescriptor {
    std::uint32_t header_00 = 0;
    std::uint8_t flags = 0; // bit 0: already registered
    std::uint8_t padding_05[3]{};
    std::uint32_t reserved_08 = 0;
    ShaderBooleanCallbackDescriptor* self_descriptor = nullptr;
    ShaderBooleanCallbackFn callback = nullptr;
};

struct ShaderBooleanRegisterHooks {
    void (*remove_slot)(ShaderBooleanCallbackDescriptor* descriptor,
                        void* user_data) = nullptr;
    void (*register_slot)(ShaderBooleanCallbackDescriptor* descriptor,
                          std::uint32_t slot,
                          void* user_data) = nullptr;
    void* user_data = nullptr;
};

struct DeviceHandleTable {
    static constexpr std::size_t kPrimaryHandleCount = 0x107;
    static constexpr std::size_t kAlternateHandleCount = 0x0b;

    std::uint8_t reserved_00[3]{};
    std::uint8_t use_primary = 0;                             // +0x03
    std::uint32_t primary_handles[kPrimaryHandleCount]{};     // +0x04..+0x41f
    std::uint32_t alternate_handles[kAlternateHandleCount]{}; // +0x420..+0x44b
    std::uint32_t active_index = 0;                           // +0x44c
};

static_assert(offsetof(DeviceHandleTable, use_primary) == 0x03,
              "DeviceHandleTable use_primary offset mismatch");
static_assert(offsetof(DeviceHandleTable, primary_handles) == 0x04,
              "DeviceHandleTable primary_handles offset mismatch");
static_assert(offsetof(DeviceHandleTable, alternate_handles) == 0x420,
              "DeviceHandleTable alternate_handles offset mismatch");
static_assert(offsetof(DeviceHandleTable, active_index) == 0x44c,
              "DeviceHandleTable active_index offset mismatch");

struct ShaderBinding {
    void (*release)(ShaderBinding*) = nullptr;
    void* user_data = nullptr;
    void (*notify)(ShaderBinding*) = nullptr;
};

struct ShaderBindings {
    static constexpr std::size_t kTableCount = 6;
    static constexpr std::size_t kColumnCount = 280;
    ShaderBinding* tables[kTableCount][kColumnCount]{};
};

// ---------------------------------------------------------------------------
// Shared COM / Constant-Table Interfaces
// ---------------------------------------------------------------------------

using ParameterHandle = const char*;

struct ConstantTableDescription {
    const char* creator = nullptr;
    std::uint32_t version = 0;
    std::uint32_t constants = 0;
};

struct ParameterDescription {
    const char* name = nullptr;
    std::uint32_t register_set = 0;
    std::uint32_t register_index = 0;
    std::uint32_t register_count = 0;
    std::uint32_t parameter_class = 0;
    std::uint32_t parameter_type = 0;
    std::uint32_t rows = 0;
    std::uint32_t columns = 0;
    std::uint32_t elements = 0;
    std::uint32_t struct_members = 0;
    std::uint32_t bytes = 0;
    const void* default_value = nullptr;
};

struct ConstantTable;

struct ConstantTableVtable {
    std::int32_t (*get_description)(ConstantTable* table,
                                    ConstantTableDescription* out_desc) = nullptr;
    std::int32_t (*get_parameter_description)(ConstantTable* table,
                                              ParameterHandle handle,
                                              ParameterDescription* out_desc,
                                              std::uint32_t* count) = nullptr;
    ParameterHandle (*get_constant)(ConstantTable* table,
                                    ParameterHandle parent,
                                    std::uint32_t index) = nullptr;
    ParameterHandle (*get_constant_by_name)(ConstantTable* table,
                                            ParameterHandle parent,
                                            const char* name) = nullptr;
};

struct ConstantTable {
    const ConstantTableVtable* vtable = nullptr;
    void* user_data = nullptr;
};

struct SurfaceLockedRect {
    std::int32_t pitch = 0;
    void* bits = nullptr;
};

struct ComResource;

struct ComResourceVtable {
    std::uint32_t (*release)(ComResource* self) = nullptr;
    std::int32_t (*get_surface_level)(ComResource* self,
                                      std::uint32_t level,
                                      ComResource** out_surface) = nullptr;
    std::int32_t (*lock_rect)(ComResource* self,
                              SurfaceLockedRect* out_locked_rect,
                              const void* rect,
                              std::uint32_t flags) = nullptr;
    std::int32_t (*unlock_rect)(ComResource* self) = nullptr;
};

struct ComResource {
    const ComResourceVtable* vtable = nullptr;
    void* user_data = nullptr;
};

struct DeviceViewport {
    std::uint32_t x = 0;
    std::uint32_t y = 0;
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    float min_depth = 0.0f;
    float max_depth = 0.0f;
};

struct GraphicsDevice;

struct GraphicsDeviceVtable {
    std::int32_t (*create_texture)(GraphicsDevice* self,
                                   std::uint32_t width,
                                   std::uint32_t height,
                                   std::uint32_t levels,
                                   std::uint32_t usage,
                                   std::uint32_t format,
                                   std::uint32_t pool,
                                   ComResource** out_texture,
                                   void* shared_handle) = nullptr;
    std::int32_t (*create_depth_stencil_surface)(GraphicsDevice* self,
                                                 std::uint32_t width,
                                                 std::uint32_t height,
                                                 std::uint32_t format,
                                                 std::uint32_t multisample,
                                                 std::uint32_t multisample_quality,
                                                 std::uint32_t discard,
                                                 ComResource** out_surface,
                                                 void* shared_handle) = nullptr;
    std::int32_t (*create_offscreen_plain_surface)(GraphicsDevice* self,
                                                   std::uint32_t width,
                                                   std::uint32_t height,
                                                   std::uint32_t format,
                                                   std::uint32_t pool,
                                                   ComResource** out_surface,
                                                   void* shared_handle) = nullptr;
    std::int32_t (*set_render_target)(GraphicsDevice* self,
                                      std::uint32_t index,
                                      ComResource* target) = nullptr;
    std::int32_t (*set_depth_stencil_surface)(GraphicsDevice* self,
                                              ComResource* depth_surface) = nullptr;
    std::int32_t (*set_viewport)(GraphicsDevice* self,
                                 const DeviceViewport* viewport) = nullptr;
    std::int32_t (*set_texture)(GraphicsDevice* self,
                                std::uint32_t stage,
                                ComResource* texture) = nullptr;
    std::uint32_t (*add_ref)(GraphicsDevice* self) = nullptr;
    std::uint32_t (*release)(GraphicsDevice* self) = nullptr;
    std::int32_t (*create_vertex_buffer)(GraphicsDevice* self,
                                         std::uint32_t length,
                                         std::uint32_t usage,
                                         std::uint32_t fvf,
                                         std::uint32_t pool,
                                         ComResource** out_buffer,
                                         void* shared_handle) = nullptr;
    std::int32_t (*create_index_buffer)(GraphicsDevice* self,
                                        std::uint32_t length,
                                        std::uint32_t usage,
                                        std::uint32_t format,
                                        std::uint32_t pool,
                                        ComResource** out_buffer,
                                        void* shared_handle) = nullptr;
    std::int32_t (*create_query)(GraphicsDevice* self,
                                 std::uint32_t query_type,
                                 ComResource** out_query) = nullptr;
    std::int32_t (*present)(GraphicsDevice* self,
                            const void* source_rect,
                            const void* dest_rect,
                            void* dest_window_override,
                            const void* dirty_region) = nullptr;
    std::int32_t (*get_render_target_data)(GraphicsDevice* self,
                                           ComResource* render_target,
                                           ComResource* dest_surface) = nullptr;
};

struct GraphicsDevice {
    const GraphicsDeviceVtable* vtable = nullptr;
    void* user_data = nullptr;
};

// ---------------------------------------------------------------------------
// Shader Manager, Slots, and Derived Shader Types
// ---------------------------------------------------------------------------

struct ShaderCallback {
    void (*destroy)(ShaderCallback* self, std::uint32_t flags) = nullptr;
    void* user_data = nullptr;
};

struct ShaderRecord {
    ComResource* vertex_shader = nullptr;
    ComResource* vertex_constants = nullptr;
    ComResource* pixel_shader = nullptr;
    ComResource* pixel_constants = nullptr;
};

struct ShaderSlotTable {
    static constexpr std::size_t kFirstOverrideIndex = 228;
    static constexpr std::size_t kSecondOverrideIndex = 229;

    void** slots = nullptr;
    std::uint8_t first_override = 0;
    std::uint8_t second_override = 0;
};

struct ShaderManager {
    static constexpr std::size_t kShaderRecordCount = 225;
    static constexpr std::size_t kCallbackCount = ShaderBindings::kColumnCount;

    std::uint32_t unknown_header[2]{};
    ShaderRecord shaders[kShaderRecordCount]{};
    ShaderCallback** callbacks = nullptr;
    ShaderBindings bindings{};
    ShaderSlotTable slot_table{};
};

struct ShaderReleaseHooks {
    void (*cleanup_bindings)(ShaderBindings& bindings, void* user_data) = nullptr;
    void* user_data = nullptr;
};

struct ShaderProgramEntry {
    std::uint32_t vertex_shader = 0;
    ConstantTable* vertex_constants = nullptr;
    std::uint32_t pixel_shader = 0;
    ConstantTable* pixel_constants = nullptr;
};

struct ShaderCtorHooks {
    const ShaderProgramEntry* programs = nullptr;
    std::size_t program_count = 0;
    const ShaderProgramEntry* fixed_program = nullptr;
    ShaderProgramEntry (*resolve_program)(std::uint32_t index, void* user_data) = nullptr;
    void (*init_base)(ShaderBase& base, void* user_data) = nullptr;
    ParameterHandle (*lookup_parameter)(ConstantTable* table,
                                        const char* name,
                                        void* user_data) = nullptr;
    void (*init_common)(ShaderBase& base,
                        ConstantTable* vertex_constants,
                        ConstantTable* pixel_constants,
                        ParameterHandle* common_handles,
                        void* shader_object,
                        void* user_data) = nullptr;
    void* user_data = nullptr;
};

struct GlassShader {
    ShaderBase base{};
    std::uint32_t vertex_shader = 0;
    std::uint32_t pixel_shader = 0;
    std::uint32_t argument = 0;
    ConstantTable* vertex_constants = nullptr;
    ConstantTable* pixel_constants = nullptr;
    ParameterHandle common_handles[16]{};
    const char* name = nullptr; // borrowed
    std::uint32_t reserved_5c = 0;
    ParameterHandle world_view_projection = nullptr;
    ParameterHandle world_matrix = nullptr;
    ParameterHandle world_inverse = nullptr;
    ParameterHandle camera_pos = nullptr;
    ParameterHandle light_dir = nullptr;
    ParameterHandle light_ambient = nullptr;
    ParameterHandle light_diffuse = nullptr;
    ParameterHandle light_specular = nullptr;
    std::uint32_t unknown_80 = 0;
    float transform[16]{};
    ParameterHandle inverse_view = nullptr;
    ParameterHandle reflection_strength = nullptr;
    ParameterHandle glass_color = nullptr;
    ParameterHandle cube_color = nullptr;
    ParameterHandle reflection_color = nullptr;
    ParameterHandle illuminate_color = nullptr;
    std::uint32_t unknown_dc[4]{};
    std::uint32_t shader_index = 0;
    std::uint32_t unknown_f0 = 0;
    std::uint32_t member_f4 = 0;
    std::uint8_t flag_f8 = 0;
    std::uint8_t padding_f9[3]{};
};

struct NormalMappedShader {
    ShaderBase base{};
    std::uint32_t vertex_shader = 0;
    std::uint32_t pixel_shader = 0;
    std::uint32_t argument = 0;
    ConstantTable* vertex_constants = nullptr;
    ConstantTable* pixel_constants = nullptr;
    ParameterHandle common_handles[16]{};
    const char* name = nullptr; // borrowed
    ParameterHandle world_view_projection = nullptr;
    ParameterHandle world_matrix = nullptr;
    ParameterHandle world_inverse = nullptr;
    ParameterHandle camera_pos = nullptr;
    ParameterHandle light_dir = nullptr;
    ParameterHandle light_dir2 = nullptr;
    ParameterHandle light_dir3 = nullptr;
    ParameterHandle light_ambient = nullptr;
    ParameterHandle light_diffuse = nullptr;
    ParameterHandle light_specular = nullptr;
    float transform[16]{};
    std::uint32_t unknown_c4[12]{};
    ParameterHandle light_points = nullptr;
    ParameterHandle light_falloff_distance = nullptr;
    ParameterHandle attenuation_factor = nullptr;
    ParameterHandle dirt_scale = nullptr;
    ParameterHandle dirt_color = nullptr;
    ParameterHandle screen_space_uv_adjust = nullptr;
    std::uint32_t unknown_10c = 0;
    std::uint8_t is_index_53 = 0;
    std::uint8_t is_index_5b = 0;
    std::uint8_t padding[2]{};
};

struct ShadowDrawShader {
    ShaderBase base{};
    std::uint32_t vertex_shader = 0;
    std::uint32_t pixel_shader = 0;
    std::uint32_t reserved_0c = 0;
    ConstantTable* vertex_constants = nullptr;
    ConstantTable* pixel_constants = nullptr;
    ParameterHandle common_handles[16]{};
    ParameterHandle world_view_projection = nullptr;
    ParameterHandle vertex_texel_offset = nullptr;
    ParameterHandle pixel_texel_offset = nullptr;
    std::uint32_t unknown_64 = 0;
    std::uint32_t unknown_68 = 0;
    std::uint32_t shader_index = 0;
};

struct CarLightsShader {
    ShaderBase base{};
    std::uint32_t vertex_program = 0;
    std::uint32_t pixel_program = 0;
    std::uint32_t unknown_0c = 0;
    ConstantTable* vertex_parameters = nullptr;
    ConstantTable* pixel_parameters = nullptr;
    ParameterHandle common_parameters[16]{};
    ParameterHandle world_view_projection = nullptr;
    ParameterHandle light_colour = nullptr;
    float transform[16]{};
    std::uint32_t variant = 0;
};

struct CarGlassShader {
    ShaderBase base{};
    std::uint32_t vertex_program = 0;
    std::uint32_t pixel_program = 0;
    std::uint32_t unknown_0c = 0;
    ConstantTable* vertex_parameters = nullptr;
    ConstantTable* pixel_parameters = nullptr;
    ParameterHandle common_parameters[16]{};
    std::uint8_t flag_58 = 0;
    std::uint8_t flag_59 = 0;
    std::uint8_t padding_5a[2]{};
    std::uint32_t member_5c = 0;
    ParameterHandle world_view_projection = nullptr;
    ParameterHandle inverse_view = nullptr;
    ParameterHandle camera_position = nullptr;
    ParameterHandle diffuse = nullptr;
    ParameterHandle reflectiveness = nullptr;
    float transform[16]{};
    std::uint32_t unknown_b4 = 0;
};

struct SeaShader {
    ShaderBase base{};
    std::uint32_t vertex_shader = 0;
    std::uint32_t pixel_shader = 0;
    std::uint32_t reserved_0c = 0;
    ConstantTable* vertex_constants = nullptr;
    ConstantTable* pixel_constants = nullptr;
    ParameterHandle common_handles[16]{};
    std::uint32_t state_58 = 0;
    ParameterHandle world_view_projection = nullptr;
    ParameterHandle world = nullptr;
    ParameterHandle eye_position = nullptr;
    ParameterHandle timer = nullptr;
    ParameterHandle texture_scale = nullptr;
    ParameterHandle bump_scale = nullptr;
    ParameterHandle sun_angle = nullptr;
    ParameterHandle wave_scale = nullptr;
    ParameterHandle bump_speed = nullptr;
    std::uint32_t state_80 = 0;
    std::uint32_t state_84 = 0;
    float matrix[16]{};
    std::uint8_t flag_c8 = 0;
    std::uint8_t untouched_tail[3]{};
};

// wsShaderBasic2d (VA 0x52ca50, vtable 0x009fe83c).
struct Basic2dShader {
    ShaderBase base{};
    std::uint32_t vertex_shader = 0;
    std::uint32_t pixel_shader = 0;
    std::uint32_t reserved_0c = 0;
    ConstantTable* vertex_constants = nullptr;
    ConstantTable* pixel_constants = nullptr;
    ParameterHandle common_handles[16]{};
    ParameterHandle world_view_projection = nullptr;   // +0x58
    ParameterHandle texture_matrix = nullptr;          // +0x5c
    ParameterHandle palette_v = nullptr;               // +0x60
    ParameterHandle vertex_light_points = nullptr;     // +0x64
    ParameterHandle pixel_light_points = nullptr;      // +0x68
    ParameterHandle light_falloff_distance = nullptr;  // +0x6c
    ParameterHandle attenuation_factor = nullptr;      // +0x70
    ParameterHandle light_diffuse = nullptr;           // +0x74
    ParameterHandle light_specular = nullptr;          // +0x78
    ParameterHandle light_ambient = nullptr;           // +0x7c
    ParameterHandle camera_pos = nullptr;              // +0x80
    ParameterHandle world_matrix = nullptr;            // +0x84
    ParameterHandle world_inverse = nullptr;           // +0x88
    ParameterHandle fake_wall = nullptr;               // +0x8c
    ParameterHandle fake_floor = nullptr;              // +0x90
    ParameterHandle screen_size = nullptr;             // +0x94
    float matrix_98[16]{};                             // +0x98 (64 bytes zeroed)
    float matrix_d8[16]{};                             // +0xd8 (64 bytes zeroed)
    float matrix_118[16]{};                            // +0x118 (64 bytes zeroed)
    std::uint8_t is_index_3 = 0;                       // +0x158 (index == 3)
    std::uint8_t padding_159[3]{};
};

// wsShaderDrift (VA 0x5788c0, vtable 0x00a01734, inherits wsShaderBasic2d with index 0xe0).
struct DriftShader {
    Basic2dShader basic2d{};
    ParameterHandle vertex_drift_icon_params = nullptr; // +0x15c
    ParameterHandle pixel_drift_icon_params = nullptr;  // +0x160
    float icon_matrix_164[16]{};                        // +0x164 (64 bytes zeroed)
};

// wsShaderDrawPrim (VA 0x5675a0, vtable 0x00a00cd4).
struct DrawPrimShader {
    ShaderBase base{};
    std::uint32_t vertex_shader = 0;
    std::uint32_t pixel_shader = 0;
    std::uint32_t reserved_0c = 0;
    ConstantTable* vertex_constants = nullptr;
    ConstantTable* pixel_constants = nullptr;
    ParameterHandle common_handles[16]{};
    std::uint32_t untouched_58[16]{};            // +0x58..+0x94 (untouched by ctor)
    ParameterHandle texture_matrix = nullptr;    // +0x98
    ParameterHandle world_view_projection = nullptr; // +0x9c
    ParameterHandle world_matrix = nullptr;      // +0xa0
    ParameterHandle inv_proj = nullptr;          // +0xa4
    ParameterHandle inv_view_proj = nullptr;     // +0xa8
    ParameterHandle softness = nullptr;          // +0xac
    ParameterHandle distortion_scale = nullptr;  // +0xb0
    ParameterHandle eye_dir = nullptr;           // +0xb4
    ParameterHandle light_pos = nullptr;         // +0xb8
    ParameterHandle light_col = nullptr;         // +0xbc
    std::uint8_t is_index_11 = 0;                // +0xc0 (index == 0x11)
    std::uint8_t padding_c1[3]{};
};

// wsShaderDepthWrite (VA 0x577f00, vtable 0x00a01638).
struct DepthWriteShader {
    ShaderBase base{};
    std::uint32_t vertex_shader = 0;
    std::uint32_t pixel_shader = 0;
    std::uint32_t reserved_0c = 0;
    ConstantTable* vertex_constants = nullptr;
    ConstantTable* pixel_constants = nullptr;
    ParameterHandle common_handles[16]{};
    std::uint32_t shader_index = 0;              // +0x58
    std::uint32_t argument_5c = 0;               // +0x5c
    ParameterHandle world_view_projection = nullptr; // +0x60
    float transform[16]{};                       // +0x64..+0xa0 (identity)
    ParameterHandle world_matrix = nullptr;      // +0xa4
    ParameterHandle world_rot = nullptr;         // +0xa8
};

// wsShaderFXAA (VA 0x5794f0, vtable 0x00a01888, fixed program index 188).
struct FxaaShader {
    ShaderBase base{};
    std::uint32_t vertex_shader = 0;
    std::uint32_t pixel_shader = 0;
    std::uint32_t reserved_0c = 0;
    ConstantTable* vertex_constants = nullptr;
    ConstantTable* pixel_constants = nullptr;
    ParameterHandle common_handles[16]{};
    ParameterHandle world_view_projection = nullptr; // +0x58
    ParameterHandle vertex_buffer_info = nullptr;    // +0x5c
    ParameterHandle pixel_buffer_info = nullptr;     // +0x60
    ParameterHandle final_tone = nullptr;            // +0x64
    float width = 0.0f;                              // +0x68
    float height = 0.0f;                             // +0x6c
    float half_texel_x = 0.0f;                       // +0x70 (0.5f / width)
    float half_texel_y = 0.0f;                       // +0x74 (0.5f / height)
    float inv_width = 0.0f;                          // +0x78 (1.0f / width)
    float inv_height = 0.0f;                         // +0x7c (1.0f / height)
    std::uint32_t reserved_80 = 0;                   // +0x80
    std::uint32_t reserved_84 = 0;                   // +0x84
};

// wsShaderDecal (VA 0x57ffe0, vtable 0x00a02270, fixed program index 128).
struct DecalShader {
    ShaderBase base{};
    std::uint32_t vertex_shader = 0;
    std::uint32_t pixel_shader = 0;
    std::uint32_t reserved_0c = 0;
    ConstantTable* vertex_constants = nullptr;
    ConstantTable* pixel_constants = nullptr;
    ParameterHandle common_handles[16]{};
    ParameterHandle world_view_projection = nullptr; // +0x58
};

// wsShaderCarPaint (VA 0x580150, vtable 0x00a02304, fixed program index 140).
struct CarPaintShader {
    ShaderBase base{};
    std::uint32_t vertex_shader = 0;
    std::uint32_t pixel_shader = 0;
    std::uint32_t reserved_0c = 0;
    ConstantTable* vertex_constants = nullptr;
    ConstantTable* pixel_constants = nullptr;
    ParameterHandle common_handles[16]{};
    std::uint32_t argument_58 = 0;                    // +0x58
    std::uint32_t member_5c = 0;                      // +0x5c
    ParameterHandle world_view_projection = nullptr;  // +0x60
    ParameterHandle inverse_view = nullptr;           // +0x64
    ParameterHandle camera_position = nullptr;        // +0x68
    ParameterHandle mud_scratch_chrome_blend = nullptr; // +0x6c
    float transform[16]{};                            // +0x70..+0xac (identity)
    std::uint32_t member_b0 = 0;                      // +0xb0
    std::uint32_t member_b4 = 0;                      // +0xb4
};

// wsShaderShadowGen (VA 0x580810, vtable 0x00a023b8).
struct ShadowGenShader {
    ShaderBase base{};
    std::uint32_t vertex_shader = 0;
    std::uint32_t pixel_shader = 0;
    std::uint32_t reserved_0c = 0;
    ConstantTable* vertex_constants = nullptr;
    ConstantTable* pixel_constants = nullptr;
    ParameterHandle common_handles[16]{};
    ParameterHandle world_view_projection = nullptr; // +0x58
    ParameterHandle skin_matrix_array = nullptr;     // +0x5c
    float transform[16]{};                           // +0x60..+0x9c (identity)
    std::uint32_t shader_index = 0;                  // +0xa0
};

// wsShaderDebug (VA 0x580ad0, vtable 0x00a02414).
struct DebugShader {
    ShaderBase base{};
    std::uint32_t vertex_shader = 0;
    std::uint32_t pixel_shader = 0;
    std::uint32_t reserved_0c = 0;
    ConstantTable* vertex_constants = nullptr;
    ConstantTable* pixel_constants = nullptr;
    ParameterHandle common_handles[16]{};
    float colour[4]{};                               // +0x58..+0x64
    ParameterHandle world_view_projection = nullptr; // +0x68
    ParameterHandle diffuse = nullptr;               // +0x6c
    float transform[16]{};                           // +0x70..+0xac (identity)
    ParameterHandle texture_dims = nullptr;          // +0xb0
};

// ---------------------------------------------------------------------------
// Device State, Resource Teardown, Texture Cache, and Pending Targets
// ---------------------------------------------------------------------------

struct DeviceResources {
    static constexpr std::size_t kArray298Count = 33;
    static constexpr std::size_t kArray420Count = 4;
    static constexpr std::size_t kQueryGroupCount = 2;
    static constexpr std::size_t kQueryGroupSize = 3;

    std::uint8_t unknown_000[0x70]{};
    ComResource* resource_070 = nullptr;
    ComResource* resource_074 = nullptr;
    ComResource* resource_078 = nullptr;
    ComResource* resource_07c = nullptr;
    std::uint8_t unknown_080[0x204 - 0x80]{};
    ComResource* resource_204 = nullptr;
    std::uint8_t unknown_208[0x214 - 0x208]{};
    ComResource* resource_214 = nullptr;
    ComResource* resource_218 = nullptr;
    ComResource* resource_21c = nullptr;
    std::uint32_t state_220[4]{};
    std::uint8_t unknown_230[0x28c - 0x230]{};
    ComResource* resource_28c = nullptr;
    ComResource* resource_290 = nullptr;
    std::uint8_t unknown_294[4]{};
    ComResource* resources_298[kArray298Count]{};
    std::uint8_t unknown_31c[0x420 - 0x31c]{};
    ComResource* resources_420[kArray420Count]{};
    ComResource* resource_430 = nullptr;
    ComResource* resource_434 = nullptr;
    ComResource* resource_438 = nullptr;
    ComResource* resource_43c = nullptr;
    ComResource* resource_440 = nullptr;
    ComResource* resource_444 = nullptr;
    ComResource* resource_448 = nullptr;
    std::uint8_t unknown_44c[0x470 - 0x44c]{};
    ComResource* queries_470[kQueryGroupCount][kQueryGroupSize]{};
};

struct DeviceDestroyHooks {
    void (*release_queries)(DeviceResources& device, void* user_data) = nullptr;
    void* user_data = nullptr;
};

struct DeviceCachedState {
    static constexpr std::size_t kWordCount = 0xa74u / 4u;
    std::uint32_t words[kWordCount]{};
};

static_assert(sizeof(DeviceCachedState) == 0xa74, "DeviceCachedState size mismatch");

struct DeviceTextureCache {
    static constexpr std::size_t kStageCount = 16;

    GraphicsDevice* device = nullptr;
    std::uint32_t texture_cache[kStageCount]{};
};

struct DevicePendingTargets {
    static constexpr std::size_t kResourceCount = 6;
    static constexpr std::uint32_t kMaxRequestedWidth = 8192u;

    std::uint8_t pending = 0;
    std::uint8_t bound = 0;
    std::uint8_t mode = 0;
    std::uint8_t bound_mode = 0;
    ComResource* resources[kResourceCount]{}; // +04/+08 color tex, +0c/+10 color surf, +14 depth, +18 readback
    DeviceViewport viewport{};
    GraphicsDevice* graphics = nullptr;
    std::uint32_t requested_width = 0;
    std::uint32_t depth_format = 0;
    std::uint32_t color_format = 0;
    std::uint32_t color_index = 0;
};

struct PendingTargetsHooks {
    bool (*prepare)(DevicePendingTargets& targets, void* user_data) = nullptr;
    void (*cleanup)(DevicePendingTargets& targets, void* user_data) = nullptr;
    void* user_data = nullptr;
};

// ---------------------------------------------------------------------------
// Query Creation, Presentation Parameters, Minimum Caps, Window, Buffer,
// and Graphics Entry Reference Lifecycle
// ---------------------------------------------------------------------------

inline constexpr std::uint32_t kQueryTypeEvent = 10u;
inline constexpr std::uint32_t kQueryTypeTimestampDisjoint = 12u;
inline constexpr std::uint32_t kBufferUsageStatic = 0x228u;
inline constexpr std::uint32_t kBufferUsageDynamic = 0x248u;
inline constexpr std::uint32_t kFormatIndex32 = 0x66u;
inline constexpr std::uint32_t kMinVertexShaderVersion = 0xfffe0300u;
inline constexpr std::uint32_t kMinPixelShaderVersion = 0xffff0300u;
inline constexpr std::uint32_t kMinTextureDimension = 4096u;
inline constexpr std::uint32_t kMinSimultaneousRenderTargets = 3u;
inline constexpr std::uint32_t kWindowStyleBordered = 0x00c00000u;
inline constexpr std::uint32_t kWindowStylePopup = 0x80000000u;
inline constexpr std::uint32_t kDwmwaExtendedFrameBounds = 9u;

struct DeviceQueryState {
    GraphicsDevice* device = nullptr; // original +0x78
    ComResource* queries[DeviceResources::kQueryGroupCount]
                        [DeviceResources::kQueryGroupSize]{}; // original +0x470
};

struct DeviceQueryHooks {
    void (*release_queries)(DeviceQueryState& state, void* user_data) = nullptr;
    void* user_data = nullptr;
};

struct DisplayMode {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::uint32_t other[4]{};
};
static_assert(sizeof(DisplayMode) == 24, "DisplayMode size mismatch");

struct PresentationState {
    const DisplayMode* modes = nullptr; // original +0x27c..+0x280 span
    std::uint32_t mode_count = 0;
    std::uint32_t backbuffer_width = 0;  // +0x1b8
    std::uint32_t backbuffer_height = 0; // +0x1bc
    std::uint32_t param_1c8 = 0;         // +0x1c8 (copied from +0x200)
    std::uint32_t windowed_flag = 0;     // +0x1d8 (fullscreen == 0)
    std::uint32_t param_1e8 = 0;         // +0x1e8 (cleared to 0)
    std::uint32_t source_200 = 0;        // +0x200
    std::uint32_t viewport_width_23c = 0;  // +0x23c
    std::uint32_t viewport_height_240 = 0; // +0x240
    std::uint32_t viewport_width_244 = 0;  // +0x244
    std::uint32_t viewport_height_248 = 0; // +0x248
    std::uint32_t param_24c = 0;         // +0x24c (copied from +0x274)
    std::uint32_t source_274 = 0;        // +0x274
    std::uint32_t requested_width = 0;   // +0x48c
    std::uint32_t requested_height = 0;  // +0x490
    std::uint8_t fullscreen = 0;         // +0x4bf
};

struct PresentationHooks {
    void (*set_viewport_size)(PresentationState& state,
                              std::uint32_t width,
                              std::uint32_t height,
                              void* user_data) = nullptr;
    void* user_data = nullptr;
};

struct DeviceCapsState {
    std::string diagnostic;                       // +0x54 (NarrowString)
    std::uint32_t texture_caps = 0;               // +0xbc (D3DCAPS9.TextureCaps)
    std::uint32_t max_texture_width = 0;          // +0xd8
    std::uint32_t max_texture_height = 0;         // +0xdc
    std::uint32_t vertex_shader_version = 0;      // +0x144
    std::uint32_t max_vertex_shader_constants = 0;// +0x148 (untouched)
    std::uint32_t pixel_shader_version = 0;       // +0x14c
    std::uint32_t simultaneous_render_targets = 0;// +0x170
};

struct MinimumCapsHooks {
    void (*assign_range)(DeviceCapsState& state,
                         const char* text,
                         std::uint32_t count,
                         void* user_data) = nullptr;
    void (*append_range)(DeviceCapsState& state,
                         const char* text,
                         std::uint32_t count,
                         void* user_data) = nullptr;
    void (*assign_terminated)(DeviceCapsState& state,
                              const char* text,
                              void* user_data) = nullptr;
    void (*append_terminated)(DeviceCapsState& state,
                              const char* text,
                              void* user_data) = nullptr;
    void* user_data = nullptr;
};

struct WindowRect {
    std::int32_t left = 0;
    std::int32_t top = 0;
    std::int32_t right = 0;
    std::int32_t bottom = 0;
};
static_assert(sizeof(WindowRect) == 16, "WindowRect size mismatch");

struct WindowState {
    std::uint32_t instance = 0;          // +0x00 (HINSTANCE)
    std::uint32_t primary_window = 0;    // +0x04 (HWND)
    std::uint32_t secondary_window = 0;  // +0x08 (HWND)
    std::uint32_t unknown_0c[4]{};       // +0x0c..+0x1b (untouched)
    std::uint32_t horizontal_offset = 0; // +0x1c
    std::uint32_t vertical_offset = 0;   // +0x20
};
static_assert(offsetof(WindowState, secondary_window) == 0x08,
              "WindowState secondary_window offset mismatch");
static_assert(offsetof(WindowState, horizontal_offset) == 0x1c,
              "WindowState horizontal_offset offset mismatch");
static_assert(offsetof(WindowState, vertical_offset) == 0x20,
              "WindowState vertical_offset offset mismatch");
static_assert(sizeof(WindowState) == 0x24, "WindowState size mismatch");

using WindowFrameQueryFn = std::int32_t (*)(std::uint32_t hwnd,
                                            std::uint32_t attribute,
                                            void* out_attribute,
                                            std::uint32_t attribute_size,
                                            void* user_data);

struct WindowFrameHooks {
    std::uint32_t (*load_library)(const char* name, void* user_data) = nullptr;
    WindowFrameQueryFn (*get_proc_address)(std::uint32_t module,
                                           const char* proc_name,
                                           void* user_data) = nullptr;
    std::int32_t (*free_library)(std::uint32_t module, void* user_data) = nullptr;
    std::int32_t (*get_window_rect)(std::uint32_t hwnd,
                                    WindowRect* out_rect,
                                    void* user_data) = nullptr;
    void* user_data = nullptr;
};

struct SecondaryWindowHooks {
    std::int32_t (*destroy_window)(std::uint32_t hwnd, void* user_data) = nullptr;
    std::int32_t (*adjust_window_rect)(WindowRect* rect,
                                       std::uint32_t style,
                                       std::int32_t has_menu,
                                       void* user_data) = nullptr;
    std::int32_t (*get_window_rect)(std::uint32_t hwnd,
                                    WindowRect* out_rect,
                                    void* user_data) = nullptr;
    std::uint32_t (*create_window)(std::uint32_t ex_style,
                                   const char16_t* class_name,
                                   const char16_t* title,
                                   std::uint32_t style,
                                   std::uint32_t x,
                                   std::uint32_t y,
                                   std::uint32_t width,
                                   std::uint32_t height,
                                   std::uint32_t parent,
                                   std::uint32_t menu,
                                   std::uint32_t instance,
                                   void* param,
                                   void* user_data) = nullptr;
    std::int32_t (*set_window_pos)(std::uint32_t hwnd,
                                   std::uint32_t insert_after,
                                   std::uint32_t x,
                                   std::uint32_t y,
                                   std::uint32_t cx,
                                   std::uint32_t cy,
                                   std::uint32_t flags,
                                   void* user_data) = nullptr;
    std::int32_t (*show_window)(std::uint32_t hwnd,
                                std::int32_t cmd_show,
                                void* user_data) = nullptr;
    std::int32_t (*set_window_long)(std::uint32_t hwnd,
                                    std::int32_t index,
                                    std::uint32_t new_long,
                                    void* user_data) = nullptr;
    void (*apply_frame)(WindowState& window, void* user_data) = nullptr;
    const WindowFrameHooks* frame_hooks = nullptr;
    void* user_data = nullptr;
};

struct ScratchBuffer {
    GraphicsDevice* device = nullptr;     // +0x00
    ComResource* vertex_buffer = nullptr; // +0x04
    ComResource* index_buffer = nullptr;  // +0x08
    std::uint32_t vertex_cursor = 0;      // +0x0c
    std::uint32_t index_cursor = 0;       // +0x10
    std::uint32_t vertex_bytes = 0;       // +0x14
    std::uint32_t index_count = 0;        // +0x18
};

struct GraphicsReferenceBase;

struct GraphicsReferenceVtable {
    void* (*destroy)(GraphicsReferenceBase* self, std::uint32_t flags) = nullptr;
};

struct GraphicsReferenceBase {
    const GraphicsReferenceVtable* vtable = nullptr;
    std::uint32_t references = 0;
    void* user_data = nullptr;
};

struct GraphicsResourcePrefix {
    std::uint32_t unknown = 0;
    // vbtable[1] holds a signed byte offset relative to &virtual_base_offsets,
    // matching original 32-bit `reinterpret_cast<char*>(resource) + 4 + vbtable[1]`.
    const std::ptrdiff_t* virtual_base_offsets = nullptr;
};

struct GraphicsEntry {
    std::uint32_t ownership = 0;
    std::uint32_t unknown = 0;
    GraphicsResourcePrefix* resource = nullptr;
};

struct GraphicsEntryTable {
    GraphicsEntry* begin = nullptr;
    GraphicsEntry* end = nullptr;
    GraphicsEntry* capacity = nullptr;
};

struct GraphicsEntryReleaseHooks {
    bool (*release_entry)(GraphicsEntry& entry, bool force, void* user_data) = nullptr;
    void (*range_error)(void* user_data) = nullptr;
    void* user_data = nullptr;
};

// ---------------------------------------------------------------------------
// Existing Preserved APIs
// ---------------------------------------------------------------------------

// elMatrix.scaleBy (0x06001651, original VA [0x458810, 0x4588a2)): scales axes 0..8, preserves 9..11.
void scale_matrix(Matrix3x4& matrix, float x, float y, float z);

// wsShader base initialization (original VA [0x5421b0, 0x542222)).
ShaderBase& init_shader_base(ShaderBase& shader);

// wsShader non-deleting base destructor (original VA [0x52c9f0, 0x52c9f6), RVA 0x12c9f0):
// restores kWsShaderVtable while preserving all remaining fields.
void destroy_shader_base(ShaderBase& shader);

// Registered shader boolean callback (original VA [0x510ec0, 0x510ed3), RVA 0x110ec0):
// normalizes *value to 0 or 1 and stores it at offset +0x14.
void apply_shader_boolean_callback(ShaderBooleanState& state, const std::uint8_t* value);

// Device indexed handle selector (original VA [0x536320, 0x536339), RVA 0x136320):
// selects primary_handles[active_index] when use_primary is nonzero, else alternate_handles[active_index].
std::uint32_t select_device_indexed_handle(const DeviceHandleTable& table);

// Shader binding cleanup (original VA [0x52f5b0, 0x52f5f3)): column-major traversal without clearing.
void cleanup_shader_bindings(ShaderBindings& bindings);

// ---------------------------------------------------------------------------
// Consolidated Shader Routines (10)
// ---------------------------------------------------------------------------

// source-56: shader-parameter-lookup (VA 0x542340..0x5423d5).
ParameterHandle lookup_shader_parameter(ConstantTable* table, const char* name);

// source-60: shader-release (VA 0x52f4c0..0x52f55a).
void release_shader_manager(ShaderManager& manager, const ShaderReleaseHooks& hooks = {});

// source-200: shader-glass-ctor (VA 0x579860..0x579aa9).
GlassShader& init_glass_shader(GlassShader& shader,
                               std::uint32_t index,
                               const char* shader_name,
                               std::uint32_t argument,
                               const ShaderCtorHooks& hooks = {});

// source-203: shader-normalmapped-ctor (VA 0x5789c0..0x578c1a).
NormalMappedShader& init_normal_mapped_shader(NormalMappedShader& shader,
                                              std::uint32_t index,
                                              const char* shader_name,
                                              std::uint32_t argument,
                                              const ShaderCtorHooks& hooks = {});

// source-249: shader-shadowdraw-ctor (VA 0x576c20..0x576ce0).
ShadowDrawShader& init_shadow_draw_shader(ShadowDrawShader& shader,
                                          std::uint32_t index,
                                          const ShaderCtorHooks& hooks = {});

// source-251: shader-carlights-ctor (VA 0x576f00..0x577039).
CarLightsShader& init_car_lights_shader(CarLightsShader& shader,
                                        std::uint32_t selected_variant,
                                        const ShaderCtorHooks& hooks = {});

// source-252: shader-carglass-ctor (VA 0x578350..0x5784e7).
CarGlassShader& init_car_glass_shader(CarGlassShader& shader,
                                      std::uint8_t first_flag,
                                      std::uint8_t second_flag,
                                      const ShaderCtorHooks& hooks = {});

// source-253: shader-sea-ctor (VA 0x577320..0x577535).
SeaShader& init_sea_shader(SeaShader& shader, const ShaderCtorHooks& hooks = {});

// source-383: shader-grid-notify-slot12 (VA 0x52f560..0x52f5a3).
void notify_shader_bindings_slot12(ShaderBindings& bindings);

// source-570: shader-slot-select (VA 0x5301b0..0x5301f5).
void* select_shader_slot(const ShaderSlotTable& table, std::uint32_t index);

// ---------------------------------------------------------------------------
// Consolidated Native Shader Registration and Derived Constructors (10)
// ---------------------------------------------------------------------------

// Decomp/native/shader_boolean_register.S (VA 0x510ee0..0x510f28).
void register_shader_boolean_callback(ShaderBooleanCallbackDescriptor& descriptor,
                                      ShaderBooleanCallbackFn callback,
                                      const ShaderBooleanRegisterHooks& hooks = {});

// Decomp/native/shader_basic2d_ctor.S (VA 0x52ca50..0x52cc23, wsShaderBasic2d).
Basic2dShader& init_basic2d_shader(Basic2dShader& shader,
                                   std::uint32_t index,
                                   const ShaderCtorHooks& hooks = {});

// Decomp/native/shader_drift_ctor.S (VA 0x5788c0..0x578955, wsShaderDrift).
DriftShader& init_drift_shader(DriftShader& shader,
                               const ShaderCtorHooks& hooks = {});

// Decomp/native/shader_drawprim_ctor.S (VA 0x5675a0..0x5676e7, wsShaderDrawPrim).
DrawPrimShader& init_draw_prim_shader(DrawPrimShader& shader,
                                      std::uint32_t index,
                                      const ShaderCtorHooks& hooks = {});

// Decomp/native/shader_depthwrite_ctor.S (VA 0x577f00..0x578047, wsShaderDepthWrite).
DepthWriteShader& init_depth_write_shader(DepthWriteShader& shader,
                                          std::uint32_t index,
                                          std::uint32_t argument_5c,
                                          const ShaderCtorHooks& hooks = {});

// Decomp/native/shader_fxaa_ctor.S (VA 0x5794f0..0x57964f, wsShaderFXAA).
FxaaShader& init_fxaa_shader(FxaaShader& shader,
                             std::uint32_t viewport_width,
                             std::uint32_t viewport_height,
                             const ShaderCtorHooks& hooks = {});

// Decomp/native/shader_global_resource_construct.S (VA 0x57ffe0..0x580067, wsShaderDecal).
DecalShader& init_decal_shader(DecalShader& shader,
                               const ShaderCtorHooks& hooks = {});

// Decomp/native/shader_camera_environment_set.S (VA 0x580150..0x5802cb, wsShaderCarPaint).
CarPaintShader& init_car_paint_shader(CarPaintShader& shader,
                                      std::uint32_t argument_58,
                                      const ShaderCtorHooks& hooks = {});

// Decomp/native/shader_skin_matrix_array_set.S (VA 0x580810..0x58093d, wsShaderShadowGen).
ShadowGenShader& init_shadow_gen_shader(ShadowGenShader& shader,
                                        std::uint32_t index,
                                        const ShaderCtorHooks& hooks = {});

// Decomp/native/shader_material_diffuse_set.S (VA 0x580ad0..0x580c33, wsShaderDebug).
DebugShader& init_debug_shader(DebugShader& shader,
                               std::uint32_t index,
                               const float (&colour)[4],
                               const ShaderCtorHooks& hooks = {});

// ---------------------------------------------------------------------------
// Consolidated Device, Query, Window, Buffer, and GraphicsEntry Routines
// ---------------------------------------------------------------------------

// source-31: query-release (VA 0x4a4d20..0x4a4d73).
void release_query_slots(
    ComResource* (&queries)[DeviceResources::kQueryGroupCount]
                           [DeviceResources::kQueryGroupSize]);
void release_device_queries(DeviceResources& device);

// source-94: query-create (VA 0x4a4c50..0x4a4d19).
void create_device_queries(DeviceQueryState& state,
                           const DeviceQueryHooks& hooks = {});

// source-197: device-destroy (VA 0x4a5c40..0x4a5e76).
void destroy_device(DeviceResources& device, const DeviceDestroyHooks& hooks = {});

// source-198: presentation-parameters (VA 0x4a33f0..0x4a362e).
void update_presentation_parameters(PresentationState& state,
                                    const PresentationHooks& hooks = {});

// source-218: device-defaults (VA 0x4a5e80..0x4a632a).
void reset_device_defaults(DeviceCachedState& state);

// source-406: minimum-caps (VA 0x4a59e0..0x4a5af9).
bool check_minimum_caps(DeviceCapsState& state,
                        std::uint8_t* vertex_shader_warning,
                        const MinimumCapsHooks& hooks = {});

// source-458: device-clear-texture-cache (VA 0x4add20..0x4add59).
void clear_device_texture_cache(DeviceTextureCache& state, std::uint32_t unused = 0);

// source-586: device-pending-targets-cleanup (VA 0x4a4ea0..0x4a4f2a).
void cleanup_pending_targets(DevicePendingTargets& targets);

// source-588: device-bind-pending-targets (VA 0x4a4f30..0x4a4faa).
bool bind_pending_targets(DevicePendingTargets& targets,
                          const PendingTargetsHooks& hooks = {});

// source-589: device-pending-targets-prepare (VA 0x4a4d80..0x4a4e9d).
bool prepare_pending_targets(DevicePendingTargets& targets,
                             const PendingTargetsHooks& hooks = {});

// source-46: window-frame (VA 0x48cab0..0x48cb2b).
void apply_window_frame_offset(WindowState& window,
                               const WindowFrameHooks& hooks = {});

// source-166: secondary-window (VA 0x48cc70..0x48ce0b).
void update_secondary_window(WindowState& window,
                             std::uint32_t width,
                             std::uint32_t height,
                             std::uint8_t popup,
                             const SecondaryWindowHooks& hooks = {});

// source-63: buffer-allocate (VA 0x5429a0..0x542a3a).
std::int32_t allocate_scratch_buffer(ScratchBuffer& buffer,
                                     GraphicsDevice* requested_device,
                                     std::uint8_t dynamic,
                                     std::uint32_t bytes,
                                     std::uint32_t count);

// source-298: buffer-release (VA 0x542a40..0x542a9b).
void release_scratch_buffer(ScratchBuffer& buffer);

// source-294: graphics-entry-release (VA 0x49ca20..0x49caa7).
bool release_graphics_entry(GraphicsEntry& entry, bool force);

// source-293: graphics-entry-release-all (VA 0x4b2400..0x4b2476).
void release_all_graphics_entries(GraphicsEntryTable& table,
                                  std::uint32_t unused = 0,
                                  const GraphicsEntryReleaseHooks& hooks = {});

// ---------------------------------------------------------------------------
// Consolidated Graphics Vector, Record48, Message Pump, and ModelViewer Types
// ---------------------------------------------------------------------------

inline constexpr std::uint32_t kGraphicsSlot16Stride = 16u;
inline constexpr std::uint32_t kGraphicsSlot16MaxCount = 0x0fffffffu;
inline constexpr std::uint32_t kGraphicsRecord68Stride = 68u;
inline constexpr std::uint32_t kGraphicsRecord68MaxCount = 0x03c3c3c3u;

inline constexpr std::uint32_t kModelViewerElapsedOffset = 0x6cu;
inline constexpr std::uint32_t kModelViewerTransformOffset = 0xb8u;
inline constexpr std::uint32_t kModelViewerHideDiagnosticsOffset = 0x138u;
inline constexpr std::uint32_t kViewerRootCameraOffset = 0x1acu;
inline constexpr std::uint32_t kCameraOutputMatrixOffset = 0x44u;
inline constexpr std::uint32_t kCameraDirMatrixOffset = 0x18u;
inline constexpr std::uint32_t kCameraPosMatrixOffset = 0x24u;

// source-452: record48-zero-copy-construct (VA 0x427010..0x42708b, RVA 0x27010).
struct Record48 {
    std::uint32_t words[12]{};
};
static_assert(sizeof(Record48) == 48, "Record48 size mismatch");

// source-2161: graphics-record68-copy-range (VA 0x49f0c0, RVA 0x9f0c0).
struct GraphicsRecord68 {
    std::uint32_t head = 0;
    std::uint32_t member[12]{};
    std::uint32_t tail[4]{};
};
static_assert(sizeof(GraphicsRecord68) == 68, "GraphicsRecord68 size mismatch");

// source-2163: graphics-pointer-vector-allocate (VAs 0x49c900 & 0x49c980).
struct GraphicsSlot16Vector {
    std::uint8_t* begin = nullptr;
    std::uint8_t* end = nullptr;
    std::uint8_t* capacity_end = nullptr;
};

struct GraphicsRecord68Vector {
    std::uint8_t* begin = nullptr;
    std::uint8_t* end = nullptr;
    std::uint8_t* capacity_end = nullptr;
};

struct GraphicsVectorHooks {
    void* (*allocate)(std::uint32_t bytes, void* user_data) = nullptr;
    void (*deallocate)(void* ptr, void* user_data) = nullptr;
    void (*on_allocation_failure)(void* user_data) = nullptr;
    void* user_data = nullptr;
};

// source-245: message-pump (VA 0x48ce10..0x48ce65, RVA 0x8ce10).
// Win32 MSG layout including POINT (28 bytes).
struct WindowMessage {
    std::uint32_t window = 0;
    std::uint32_t message = 0;
    std::uint32_t wparam = 0;
    std::int32_t lparam = 0;
    std::uint32_t time = 0;
    std::int32_t x = 0;
    std::int32_t y = 0;
};
static_assert(sizeof(WindowMessage) == 28, "WindowMessage size mismatch");

struct MessagePumpHooks {
    std::int32_t (*peek)(WindowMessage* msg,
                         std::uint32_t hwnd,
                         std::uint32_t filter_min,
                         std::uint32_t filter_max,
                         std::uint32_t remove_msg,
                         void* user_data) = nullptr;
    std::int32_t (*translate)(const WindowMessage* msg, void* user_data) = nullptr;
    std::int32_t (*dispatch)(const WindowMessage* msg, void* user_data) = nullptr;
    void* user_data = nullptr;
};

// source-2043: model-viewer-transform-update (VA 0x43fc60, RVA 0x3fc60).
struct ModelViewerTransform {
    void (*update)(ModelViewerTransform* self,
                   float elapsed,
                   int arg0,
                   int arg1,
                   int arg2,
                   void* user_data) = nullptr;
    void* user_data = nullptr;
    std::uint8_t matrix[48]{};
};

struct ModelViewerCamera {
    std::uint8_t matrix[48]{};
};

struct ModelViewerRoot {
    ModelViewerCamera* camera = nullptr;
};

struct ModelViewer {
    ModelViewerRoot* root = nullptr;
    float elapsed = 0.0f;
    ModelViewerTransform transform{};
    std::uint8_t hide_diagnostics = 0;
};

struct ModelViewerDebugOutput {
    void (*print)(ModelViewerDebugOutput* self,
                  int channel,
                  int row,
                  int col,
                  const char* fmt,
                  double x,
                  double y,
                  double z,
                  void* user_data) = nullptr;
    void* user_data = nullptr;
};

struct ModelViewerHooks {
    ModelViewerDebugOutput* (*get_debug_output)(void* user_data) = nullptr;
    void* user_data = nullptr;
};

// source-452: record48-zero-copy-construct (VA 0x427010..0x42708b).
// Zeroes all 12 words before three sequential 16-byte snapshots so overlapping
// source/destination addresses observe the exact zero-then-copy order.
Record48* construct_record48_zero_copy(Record48& out, const void* source);

// source-2160: graphics-slot16-copy-range (VA 0x49f090, RVA 0x9f090).
// Forward 16-byte snapshot copy; skips load/store when destination address is 0
// while still advancing destination by 16 per slot.
std::uintptr_t copy_graphics_slot16_range(const void* first,
                                          const void* last,
                                          void* destination);

// source-2161: graphics-record68-copy-range (VA 0x49f0c0, RVA 0x9f0c0).
// Forward 68-byte record copy preserving head, zero-then-copy 48-byte member,
// and four trailing words; skips null destination while advancing by 68.
GraphicsRecord68* copy_graphics_record68_range(const GraphicsRecord68* begin,
                                               const GraphicsRecord68* end,
                                               GraphicsRecord68* destination);

// source-2163: graphics-pointer-vector-allocate (VA 0x49c900, RVA 0x9c900).
void allocate_graphics_slot16_vector(GraphicsSlot16Vector& vec,
                                     std::uint32_t count,
                                     const GraphicsVectorHooks& hooks = {});

// source-2163: graphics-pointer-vector-allocate second entry (VA 0x49c980, RVA 0x9c980).
void allocate_graphics_record68_vector(GraphicsRecord68Vector& vec,
                                       std::uint32_t count,
                                       const GraphicsVectorHooks& hooks = {});

// source-245: message-pump (VA 0x48ce10..0x48ce65, RVA 0x8ce10).
// Caches peek before first poll, caches dispatch/translate on first nonzero poll,
// and drains all queued messages (including WM_QUIT) with PM_REMOVE = 1.
void pump_window_messages(const MessagePumpHooks& hooks);

// source-2043: model-viewer-transform-update (VA 0x43fc60, RVA 0x3fc60).
void update_model_viewer_transform(ModelViewer& viewer,
                                   const ModelViewerHooks& hooks = {});

// ---------------------------------------------------------------------------
// Consolidated Graphics Record24, Record28, Record44, Record48, and Record68
// Container & Range Helpers (source-374, 375, 376, 392, 420, 424, 445,
//                            567, 568, 917, 1311, 1888)
// ---------------------------------------------------------------------------

inline constexpr std::uint32_t kRecord24Stride = 24u;
inline constexpr std::uint32_t kRecord24MaxCount = 0x0aaaaaaau;

struct Record24Vector {
    std::uint8_t* begin = nullptr;
    std::uint8_t* end = nullptr;
    std::uint8_t* capacity_end = nullptr;
};

struct Record24AppendHooks {
    void (*grow)(Record24Vector& vec, std::uint8_t* old_end, void* user_data) = nullptr;
    void* user_data = nullptr;
};

// source-376: record28-erase-range (VA 0x4b2480).
struct Record28 {
    std::uint32_t words[7]{};
};
static_assert(sizeof(Record28) == 28, "Record28 size mismatch");

struct Record28Vector {
    Record28* begin = nullptr;
    Record28* end = nullptr;
    Record28* capacity_end = nullptr;
};

// source-392: record44-copy-range (VA 0x4b31e0..0x4b3253).
// Bytes 25..27 are never read or written by the original range copy.
struct Record44 {
    std::uint32_t word0 = 0;
    std::uint32_t word4 = 0;
    std::uint32_t word8 = 0;
    std::uint32_t word12 = 0;
    std::uint32_t word16 = 0;
    std::uint32_t word20 = 0;
    std::uint8_t byte24 = 0;
    std::uint8_t untouched25[3]{};
    std::uint32_t word28 = 0;
    std::uint32_t word32 = 0;
    std::uint32_t word36 = 0;
    std::uint32_t word40 = 0;
};
static_assert(sizeof(Record44) == 44, "Record44 size mismatch");
static_assert(offsetof(Record44, word28) == 28, "Record44 word28 offset mismatch");

// source-420 / source-1311: record48-copy-retain & record48-range-copy-retain
// (VAs 0x4b4310 & 0x4b3eb0; 48 bytes on 32-bit x86, native pointer width here).
struct RetainedRecordHeader {
    std::uint32_t unknown = 0;
    std::uint32_t references = 0;
};

struct RetainedRecord48 {
    RetainedRecordHeader* retained[4]{};
    std::uint32_t words[8]{};
};

// source-917: record48-default-construct-range (VA 0x541f40).
// Partial default initialization preserves +36..+39 and +45..+47.
struct PartialRecord48 {
    std::uint32_t zeroed_words[9]{}; // +0 .. +32
    std::uint32_t preserved_word = 0; // +36
    std::uint32_t zeroed_word40 = 0;  // +40
    std::uint8_t zeroed_byte44 = 0;   // +44
    std::uint8_t preserved_tail[3]{}; // +45 .. +47
};
static_assert(sizeof(PartialRecord48) == 48, "PartialRecord48 size mismatch");
static_assert(offsetof(PartialRecord48, preserved_word) == 36,
              "PartialRecord48 preserved_word offset mismatch");
static_assert(offsetof(PartialRecord48, zeroed_word40) == 40,
              "PartialRecord48 zeroed_word40 offset mismatch");
static_assert(offsetof(PartialRecord48, zeroed_byte44) == 44,
              "PartialRecord48 zeroed_byte44 offset mismatch");

// source-567 / source-568: record68-range-copy & record68-copy-construct
// (VAs 0x509e60 & 0x509ef0). Copies 13 scalar words then a 16-byte tail snapshot.
struct Record68 {
    std::uint32_t fields[13]{};
    std::uint32_t tail[4]{};
};
static_assert(sizeof(Record68) == 68, "Record68 size mismatch");

// source-374: record24-growth-capacity (VA 0x543310..0x543359).
// Uses VectorHeader32 from common/types.hpp to model 32-bit address word wrapping.
std::uint32_t select_record24_growth_capacity(const VectorHeader32& header,
                                              std::uint32_t required);

// source-1888: record24-allocate (VA 0x543360).
void* allocate_record24_storage(std::uint32_t count,
                                const GraphicsVectorHooks& hooks = {});

// source-375: record24-range-copy (VA 0x4b3e40).
// Forward 16-byte then 8-byte snapshot copy; skips null destination while advancing.
std::uint8_t* copy_record24_range(const void* first,
                                  const void* last,
                                  void* destination);

// source-424: record24-rotate (VA 0x5434f0..0x5435f6).
// GCD-cycle left rotation of adjacent 24-byte ranges [first, middle) and [middle, last).
void rotate_record24_range(std::uint8_t* first,
                           std::uint8_t* middle,
                           std::uint8_t* last);

// source-445: record24-append-one (VA 0x4b2500).
// Alias-aware 24-byte append: rebases internal sources after growth, copies 16 then 8 bytes.
void append_record24(Record24Vector& vec,
                     const void* source,
                     const Record24AppendHooks& hooks = {});

// source-376: record28-erase-range (VA 0x4b2480).
Record28** erase_record28_range(Record28Vector& vec,
                                Record28** result,
                                Record28* first,
                                Record28* last);

// source-392: record44-copy-range (VA 0x4b31e0..0x4b3253).
Record44* copy_record44_range(const Record44* begin,
                              const Record44* end,
                              Record44* destination);

// source-420: record48-copy-retain (VA 0x4b4310).
RetainedRecord48* copy_retain_record48(RetainedRecord48& dst,
                                       const RetainedRecord48& src);

// source-1311: record48-range-copy-retain (VA 0x4b3eb0).
RetainedRecord48* copy_retain_record48_range(const RetainedRecord48* first,
                                             const RetainedRecord48* last,
                                             RetainedRecord48* destination);

// source-917: record48-default-construct-range (VA 0x541f40).
void default_construct_record48_range(PartialRecord48* first, std::uint32_t count);

// source-568: record68-copy-construct (VA 0x509ef0).
Record68* copy_construct_record68(Record68& dst, const Record68& src);

// source-567: record68-range-copy (VA 0x509e60..0x509eea).
Record68* copy_record68_range(const Record68* first,
                              const Record68* last,
                              Record68* destination);

// ---------------------------------------------------------------------------
// Consolidated Native Graphics Shutdown, Table Disposal, Range Destroy,
// and Window Cleanup Routines (10)
// ---------------------------------------------------------------------------

inline constexpr std::uint32_t kAnimationResourceMetadataVa = 0x00baac7cu;
inline constexpr std::uint32_t kModelResourceMetadataVa = 0x00baac9cu;
inline constexpr std::uint32_t kTextureResourceMetadataVa = 0x00baac54u;
inline constexpr std::uint16_t kGraphicsResourceManagerGuardWord = 0x0100u;
inline constexpr std::uint8_t kGraphicsResourceManagerGuardByte = 0x5cu;
inline constexpr std::size_t kGraphicsResourceManagerNativeBytes = 0x58u;
inline constexpr std::size_t kGraphicsEntryTableNativeBytes = 0x10u;
inline constexpr char16_t kWindowClassName[] = u"Octane5WindowClass";

struct GraphicsResourceRecord {
    std::int32_t name_offset = 0;
    std::uint32_t references = 0;
};
static_assert(sizeof(GraphicsResourceRecord) == 8, "GraphicsResourceRecord size mismatch");

// 0x58-byte lazy-initialized graphics resource manager wrapper
// (animation 0xc0d3dc / model 0xc0d3e0 / texture 0xc0d3f0).
struct GraphicsResourceManagerShell {
    std::uint16_t head_guard_word = 0;          // +0x00 (set to 0x0100 on lazy init)
    std::uint8_t head_guard_byte = 0;           // +0x02 (set to 0x5c on lazy init)
    std::uint8_t padding_03 = 0;
    std::int16_t* handle_to_dense = nullptr;    // +0x04 in 32-bit original
    GraphicsResourceRecord* records = nullptr;  // +0x28 in 32-bit original
    std::uint32_t metadata_va = 0;
    std::uint16_t tail_guard_word = 0;          // +0x54 (set to 0x0100 on lazy init)
    std::uint8_t tail_guard_byte = 0;           // +0x56 (set to 0x5c on lazy init)
    std::uint8_t padding_57 = 0;
    void* user_data = nullptr;
};

struct GraphicsRangeDestroyHooks {
    GraphicsResourceManagerShell* (*allocate_manager)(std::size_t bytes,
                                                      void* user_data) = nullptr;
    void (*construct_manager)(GraphicsResourceManagerShell& manager,
                              std::uint32_t metadata_va,
                              void* user_data) = nullptr;
    void (*remove_handle)(GraphicsResourceManagerShell& manager,
                          std::int32_t handle,
                          void* user_data) = nullptr;
    void* user_data = nullptr;
};

struct GraphicsTableDisposeHooks {
    void (*destroy_range)(GraphicsEntry* begin,
                          GraphicsEntry* end,
                          void* user_data) = nullptr;
    void (*delete_storage)(void* ptr, void* user_data) = nullptr;
    void (*delete_table)(GraphicsEntryTable* table, void* user_data) = nullptr;
    GraphicsRangeDestroyHooks range_hooks{};
    void* user_data = nullptr;
};

struct ShutdownBufferRecord {
    void* begin = nullptr;
    void* end = nullptr;
    void* capacity = nullptr;
};

// Decomp/native/shutdown_buffer_records_destroy.S (VA 0x49fbd0..0x49fc41).
// Three 12-byte vector triples (+0x00, +0x0c, +0x18), deleted in reverse order.
struct ShutdownBufferRecords {
    ShutdownBufferRecord records[3]{};
};

struct ShutdownBufferRecordsHooks {
    void (*delete_storage)(void* ptr, void* user_data) = nullptr;
    void* user_data = nullptr;
};

// Decomp/native/window_handles_cleanup.S (VA 0x48c690..0x48c6d5).
struct WindowCleanupHooks {
    std::int32_t (*destroy_window)(std::uint32_t hwnd, void* user_data) = nullptr;
    std::int32_t (*unregister_class)(const char16_t* class_name,
                                     std::uint32_t instance,
                                     void* user_data) = nullptr;
    void* user_data = nullptr;
};

struct GraphicsOwnedObject {
    void (*destroy)(GraphicsOwnedObject* self, std::uint32_t flags) = nullptr;
    void* user_data = nullptr;
};

// 16-byte extended table header allocated lazily by graphics_shutdown (0xc0d434 / 0xc0d438).
struct GraphicsEntryTableSlot {
    GraphicsEntryTable table{};
    std::uint32_t reserved_0c = 0;
};

struct GraphicsShutdownVector {
    void* begin = nullptr;
    void* end = nullptr;
    void* capacity = nullptr;
};

struct GraphicsShutdownGlobals {
    GraphicsOwnedObject* object_bfcd10 = nullptr;                  // 0xbfcd10
    GraphicsOwnedObject* shader_manager_bfcd04 = nullptr;          // 0xbfcd04
    ShutdownBufferRecords* shutdown_buffers_bfcc70 = nullptr;      // 0xbfcc70
    GraphicsOwnedObject* object_bfcd00 = nullptr;                  // 0xbfcd00
    GraphicsOwnedObject* object_bfcd0c = nullptr;                  // 0xbfcd0c
    GraphicsEntryTable* table_42c = nullptr;                       // 0xc0d42c
    GraphicsEntryTable* table_430 = nullptr;                       // 0xc0d430
    GraphicsEntryTable* table_434 = nullptr;                       // 0xc0d434
    GraphicsEntryTable* table_438 = nullptr;                       // 0xc0d438
    GraphicsResourceManagerShell* animation_manager_3dc = nullptr; // 0xc0d3dc
    GraphicsResourceManagerShell* model_manager_3e0 = nullptr;     // 0xc0d3e0
    GraphicsResourceManagerShell* texture_manager_3f0 = nullptr;   // 0xc0d3f0
    GraphicsShutdownVector* vector_bfcd18 = nullptr;               // 0xbfcd18
    WindowState* window_bfcc28 = nullptr;                          // 0xbfcc28
};

struct GraphicsShutdownState {
    std::uint8_t shutting_down_50 = 0;       // +0x50 (set to 1 on entry)
    ScratchBuffer scratch_buffer_214{};      // +0x214 (released via 0x542a40)
    ComResource* resource_3a0 = nullptr;     // +0x3a0 (COM Release via vtable+8)
    std::uint8_t flushing_414 = 0;           // +0x414 (1 during flush/release, then 0)
    std::uint32_t handles_458[4]{};          // +0x458..+0x464 (closed as [2],[0],[3],[1])
    std::uint8_t initialized_ba0 = 0;        // +0xba0 (cleared to 0 at exit)
    DeviceResources device_resources{};      // torn down via destroy_device (0x4a5c40)
    void* resource_subobject_3a0 = nullptr;  // opaque pointer for flush_resources (0x542f80)
};

struct GraphicsShutdownHooks {
    GraphicsEntryTableSlot* (*allocate_table)(std::size_t bytes, void* user_data) = nullptr;
    void (*delete_storage)(void* ptr, void* user_data) = nullptr;
    void (*destroy_shutdown_buffers)(ShutdownBufferRecords& records,
                                     void* user_data) = nullptr;
    void (*release_all_entries)(GraphicsEntryTable& table, void* user_data) = nullptr;
    void (*dispose_table_42c)(GraphicsShutdownGlobals& globals, void* user_data) = nullptr;
    void (*dispose_table_434)(GraphicsShutdownGlobals& globals, void* user_data) = nullptr;
    void (*dispose_table_438)(GraphicsShutdownGlobals& globals, void* user_data) = nullptr;
    void (*dispose_table_430)(GraphicsShutdownGlobals& globals, void* user_data) = nullptr;
    void (*release_scratch)(ScratchBuffer& buffer, void* user_data) = nullptr;
    void (*flush_resources)(GraphicsShutdownState& state, void* user_data) = nullptr;
    void (*destroy_device_hook)(DeviceResources& device, void* user_data) = nullptr;
    void (*cleanup_window)(WindowState& window, void* user_data) = nullptr;
    std::int32_t (*close_handle)(std::uint32_t handle, void* user_data) = nullptr;
    GraphicsEntryReleaseHooks entry_release_hooks{};
    GraphicsTableDisposeHooks table_42c_hooks{};
    GraphicsTableDisposeHooks table_434_hooks{};
    GraphicsTableDisposeHooks table_438_hooks{};
    GraphicsTableDisposeHooks table_430_hooks{};
    DeviceDestroyHooks device_destroy_hooks{};
    WindowCleanupHooks window_cleanup_hooks{};
    void* user_data = nullptr;
};

// Decomp/native/graphics_range_destroy_430.S (VA 0x49d820..0x49d990).
// Destroys [begin, end) releasing virtual-base refcounted resource (+0x08) and
// non-negative animation resource handle (+0x04) via manager 0xc0d3dc (metadata 0xbaac7c).
void destroy_graphics_range_430(GraphicsEntry* begin,
                                GraphicsEntry* end,
                                GraphicsResourceManagerShell*& animation_manager,
                                const GraphicsRangeDestroyHooks& hooks = {});

// Decomp/native/graphics_range_destroy_434.S (VA 0x49d990..0x49db00).
// Destroys [begin, end) via model resource manager 0xc0d3e0 (metadata 0xbaac9c).
void destroy_graphics_range_434(GraphicsEntry* begin,
                                GraphicsEntry* end,
                                GraphicsResourceManagerShell*& model_manager,
                                const GraphicsRangeDestroyHooks& hooks = {});

// Decomp/native/graphics_range_destroy_438.S (VA 0x49d6b0..0x49d820).
// Destroys [begin, end) via texture resource manager 0xc0d3f0 (metadata 0xbaac54).
void destroy_graphics_range_438(GraphicsEntry* begin,
                                GraphicsEntry* end,
                                GraphicsResourceManagerShell*& texture_manager,
                                const GraphicsRangeDestroyHooks& hooks = {});

// Decomp/native/graphics_table_dispose_42c.S (VA 0x4b2cc0..0x4b2d19).
// Disposes global table 0xc0d42c using destroy_graphics_range_434 (VA 0x49d990).
void dispose_graphics_table_42c(GraphicsEntryTable*& table_slot,
                                GraphicsResourceManagerShell*& model_manager,
                                const GraphicsTableDisposeHooks& hooks = {});

// Decomp/native/graphics_table_dispose_430.S (VA 0x4b2c00..0x4b2c59).
// Disposes global table 0xc0d430 using destroy_graphics_range_430 (VA 0x49d820).
void dispose_graphics_table_430(GraphicsEntryTable*& table_slot,
                                GraphicsResourceManagerShell*& animation_manager,
                                const GraphicsTableDisposeHooks& hooks = {});

// Decomp/native/graphics_table_dispose_434.S (VA 0x4b2c60..0x4b2cb9).
// Disposes global table 0xc0d434 using destroy_graphics_range_434 (VA 0x49d990).
void dispose_graphics_table_434(GraphicsEntryTable*& table_slot,
                                GraphicsResourceManagerShell*& model_manager,
                                const GraphicsTableDisposeHooks& hooks = {});

// Decomp/native/graphics_table_dispose_438.S (VA 0x4b2ba0..0x4b2bf9).
// Disposes global table 0xc0d438 using destroy_graphics_range_438 (VA 0x49d6b0).
void dispose_graphics_table_438(GraphicsEntryTable*& table_slot,
                                GraphicsResourceManagerShell*& texture_manager,
                                const GraphicsTableDisposeHooks& hooks = {});

// Decomp/native/shutdown_buffer_records_destroy.S (VA 0x49fbd0..0x49fc41).
// Deletes non-null buffer storage in reverse order (record 2, 1, 0) and clears triples.
void destroy_shutdown_buffer_records(ShutdownBufferRecords& records,
                                     const ShutdownBufferRecordsHooks& hooks = {});

// Decomp/native/window_handles_cleanup.S (VA 0x48c690..0x48c6d5).
// Destroys primary/secondary window handles (+0x04, +0x08), unregisters
// "Octane5WindowClass" if instance (+0x00) is non-zero, and clears all three slots.
void cleanup_window_handles(WindowState& window,
                            const WindowCleanupHooks& hooks = {});

// Decomp/native/graphics_shutdown.S (VA 0x4a08e0..0x4a0ae1).
// Full wsGraphics shutdown sequence coordinating owned objects, buffer records,
// table entry releases, four table disposals (42c/434/438/430), scratch buffer,
// resource flush & COM release, device destroy, window cleanup, and handle close.
void shutdown_graphics(GraphicsShutdownState& state,
                       GraphicsShutdownGlobals& globals,
                       const GraphicsShutdownHooks& hooks = {});

// ---------------------------------------------------------------------------
// Consolidated Native Window, Graphics Config, Target Creation, Device
// Restore, Sampler Bias, and Error Formatting Routines (11)
// ---------------------------------------------------------------------------

inline constexpr std::uint32_t kWindowStyleOverlappedWindow = 0x00cf0000u;
inline constexpr std::int32_t kWindowLongStyleIndex = -16;
inline constexpr std::int32_t kWindowLongUserDataIndex = -21;
inline constexpr std::uint32_t kWindowMessageNcCreate = 0x81u;
inline constexpr std::int32_t kWindowPosInsertNoTopMost = -2;
inline constexpr std::uint32_t kWindowPosFlagsFullscreen = 0x62u;
inline constexpr std::uint32_t kWindowPosFlagsWindowed = 0x60u;
inline constexpr std::uint32_t kMonitorDefaultToNearest = 2u;
inline constexpr std::uint32_t kMonitorInfoSize = 0x28u;
inline constexpr char kGraphicsConfigFilename[] = "graphics.dat";
inline constexpr std::uint32_t kGraphicsConfigRecordBytes = 0x24u;
inline constexpr std::uint32_t kGraphicsConfigMaxDimension = 30000u;
inline constexpr std::int32_t kVirtualKeyShift = 0x10;
inline constexpr std::int32_t kVirtualKeyControl = 0x11;
inline constexpr std::uint32_t kFormatA8R8G8B8 = 0x15u;
inline constexpr std::uint32_t kSamplerStateMipMapLodBias = 8u;
inline constexpr std::uint32_t kDeviceRestoreScratchVertexBytes = 0x1000000u;
inline constexpr std::uint32_t kDeviceRestoreScratchIndexCount = 0x60000u;

struct MonitorInfo {
    std::uint32_t cb_size = 0;
    WindowRect rc_monitor{};
    WindowRect rc_work{};
    std::uint32_t flags = 0;
};
static_assert(sizeof(MonitorInfo) == 0x28, "MonitorInfo size mismatch");

// Subset of wsWindow layout touched by Decomp/native/window_mode.S.
struct WindowModeState {
    std::uint32_t primary_window = 0; // +0x04 (HWND)
    std::int32_t pos_x = 0;           // +0x0c
    std::int32_t pos_y = 0;           // +0x10
    std::uint8_t fullscreen = 0;      // +0x28
};

struct WindowModeHooks {
    std::int32_t (*set_window_long)(std::uint32_t hwnd,
                                    std::int32_t index,
                                    std::uint32_t new_long,
                                    void* user_data) = nullptr;
    std::int32_t (*adjust_window_rect)(WindowRect* rect,
                                       std::uint32_t style,
                                       std::int32_t has_menu,
                                       void* user_data) = nullptr;
    std::uint32_t (*monitor_from_point)(std::int32_t x,
                                        std::int32_t y,
                                        std::uint32_t flags,
                                        void* user_data) = nullptr;
    std::int32_t (*get_monitor_info)(std::uint32_t monitor,
                                     MonitorInfo* out_info,
                                     void* user_data) = nullptr;
    std::int32_t (*set_window_pos)(std::uint32_t hwnd,
                                   std::int32_t insert_after,
                                   std::int32_t x,
                                   std::int32_t y,
                                   std::int32_t cx,
                                   std::int32_t cy,
                                   std::uint32_t flags,
                                   void* user_data) = nullptr;
    void* user_data = nullptr;
};

struct WindowCreateStruct {
    void* create_params = nullptr;
};

struct WindowDispatchHooks {
    std::intptr_t (*set_window_user_data)(std::uint32_t hwnd,
                                          std::int32_t index,
                                          void* user_object,
                                          void* user_data) = nullptr;
    void* (*get_window_user_data)(std::uint32_t hwnd,
                                  std::int32_t index,
                                  void* user_data) = nullptr;
    std::intptr_t (*object_handler)(void* object,
                                    std::uint32_t hwnd,
                                    std::uint32_t message,
                                    std::uintptr_t wparam,
                                    std::uintptr_t lparam,
                                    void* user_data) = nullptr;
    std::intptr_t (*def_window_proc)(std::uint32_t hwnd,
                                     std::uint32_t message,
                                     std::uintptr_t wparam,
                                     std::uintptr_t lparam,
                                     void* user_data) = nullptr;
    void* user_data = nullptr;
};

struct GraphicsCriticalSectionHooks {
    void (*enter_lock)(void* lock, void* user_data) = nullptr;
    void (*leave_lock)(void* lock, void* user_data) = nullptr;
    void* user_data = nullptr;
};

struct GraphicsRegisteredList {
    void** begin = nullptr;    // +0xa78
    void** end = nullptr;      // +0xa7c
    void** capacity = nullptr; // +0xa80
    void* lock_a84 = nullptr;  // +0xa84 (CRITICAL_SECTION)
};

struct GraphicsSaveDevice;

struct GraphicsSaveDeviceVtable {
    bool (*exists)(GraphicsSaveDevice* self, const char* path) = nullptr;       // +0x00
    bool (*create)(GraphicsSaveDevice* self,
                   const char* path,
                   std::uint32_t size) = nullptr;                               // +0x04
    bool (*open)(GraphicsSaveDevice* self,
                 const char* path,
                 std::uint32_t mode) = nullptr;                                 // +0x08
    void (*close)(GraphicsSaveDevice* self) = nullptr;                          // +0x0c
    bool (*remove)(GraphicsSaveDevice* self, const char* path) = nullptr;       // +0x14
    bool (*read)(GraphicsSaveDevice* self,
                 std::uint32_t offset,
                 void* buffer,
                 std::uint32_t size,
                 std::uint32_t* out_read) = nullptr;                            // +0x18
    bool (*write)(GraphicsSaveDevice* self,
                  std::uint32_t offset,
                  const void* buffer,
                  std::uint32_t size) = nullptr;                                // +0x1c
};

struct GraphicsSaveDevice {
    const GraphicsSaveDeviceVtable* vtable = nullptr;
    void* user_data = nullptr;
};

struct GraphicsConfigState {
    std::uint32_t backbuffer_width_1b8 = 0;  // +0x1b8
    std::uint32_t backbuffer_height_1bc = 0; // +0x1bc
    std::uint32_t windowed_1d8 = 0;          // +0x1d8 (0 => fullscreen bit 1)
    std::uint8_t flag_4ba = 0;               // +0x4ba (bit 1)
    std::uint8_t fullscreen_4bf = 0;         // +0x4bf (bit 0)
    std::uint32_t field_9a4 = 0;             // +0x9a4
    std::uint32_t channels_a2c[12]{};        // +0xa2c..+0xa58
    std::uint8_t flag_a5d = 0;               // +0xa5d (bit 2)
    std::uint32_t aux_field_260 = 0;         // [0xbfcd0c]+0x260
    float resource_scale_40 = 0.0f;          // [0xbfcd00]+0x40
};

struct GraphicsLoadHooks {
    std::uint16_t (*get_async_key_state)(std::int32_t vk, void* user_data) = nullptr;
    void (*set_viewport_size)(GraphicsConfigState& state,
                              std::uint32_t width,
                              std::uint32_t height,
                              void* user_data) = nullptr;
    void (*resize_resources)(float scale,
                             bool allow_rollback,
                             void* user_data) = nullptr;
    void* user_data = nullptr;
};

struct GraphicsCommandLineOptionsState {
    std::int32_t window_pos_x_20c = 0; // +0x20c
    std::int32_t window_pos_y_210 = 0; // +0x210
    std::uint8_t fullscreen_4bf = 0;   // +0x4bf
};

struct GraphicsErrorFormatHooks {
    const char* (*lookup_error_text)(std::int32_t error_code, void* user_data) = nullptr;
    void* user_data = nullptr;
};

struct GraphicsRenderTargetsState {
    std::string error_54;                      // +0x54
    GraphicsDevice* device_78 = nullptr;       // +0x78
    std::uint32_t depth_format_1e0 = 0;        // +0x1e0
    std::uint32_t colour_format_1f8 = 0;       // +0x1f8
    std::uint32_t target_width_23c = 0;        // +0x23c
    std::uint32_t target_height_240 = 0;       // +0x240
    ComResource* colour_textures_420[2]{};     // +0x420, +0x424
    ComResource* colour_surfaces_428[2]{};     // +0x428, +0x42c
    ComResource* depth_surface_430 = nullptr;  // +0x430
    ComResource* aux_b_texture_444 = nullptr;  // +0x444
    ComResource* aux_b_surface_448 = nullptr;  // +0x448
    std::uint8_t aux_b_enabled_a5f = 0;        // +0xa5f
    std::uint32_t effect_format_1fc = 0;       // +0x1fc
    ComResource* effect_texture_434 = nullptr; // +0x434
    ComResource* effect_surface_438 = nullptr; // +0x438
    ComResource* aux_a_texture_43c = nullptr;  // +0x43c
    ComResource* aux_a_surface_440 = nullptr;  // +0x440
    std::uint8_t effect_enabled_4bc = 0;       // +0x4bc
    std::uint8_t aux_a_enabled_a5e = 0;        // +0xa5e
};

struct GraphicsRestorable;

struct GraphicsRestorableVtable {
    bool (*restore)(GraphicsRestorable* self) = nullptr; // +0x08
};

struct GraphicsRestorable {
    const GraphicsRestorableVtable* vtable = nullptr;
    void* user_data = nullptr;
};

struct GraphicsDeviceRestoreState {
    GraphicsDevice* device_78 = nullptr;                 // +0x78
    std::uint32_t device_flag_7c = 0;                    // +0x7c (non-zero => early return true)
    std::uint8_t flag_9e = 0;                            // +0x9e (bit 0 => scratch dynamic flag)
    ScratchBuffer scratch_214{};                         // +0x214
    std::uint8_t device_lost_a74 = 0;                    // +0xa74 (cleared on success)
    GraphicsRestorable** registered_begin_a78 = nullptr; // +0xa78
    GraphicsRestorable** registered_end_a7c = nullptr;   // +0xa7c
    void* lock_a84 = nullptr;                            // +0xa84
    GraphicsRestorable* manager_bfcd0c = nullptr;        // [0xbfcd0c]
    DeviceCachedState* cached_state = nullptr;
    DeviceQueryState* query_state = nullptr;
    GraphicsRenderTargetsState* render_targets = nullptr;
};

struct GraphicsDeviceRestoreHooks {
    GraphicsCriticalSectionHooks lock_hooks{};
    void (*create_queries)(GraphicsDeviceRestoreState& state, void* user_data) = nullptr;
    bool (*create_colour_targets_hook)(GraphicsDeviceRestoreState& state,
                                       void* user_data) = nullptr;
    bool (*create_effect_target)(GraphicsDeviceRestoreState& state,
                                 void* user_data) = nullptr;
    bool (*create_aux_target_a)(GraphicsDeviceRestoreState& state,
                                void* user_data) = nullptr;
    bool (*create_aux_target_b_hook)(GraphicsDeviceRestoreState& state,
                                     void* user_data) = nullptr;
    std::int32_t (*allocate_scratch)(ScratchBuffer& buffer,
                                     GraphicsDevice* device,
                                     std::uint8_t dynamic,
                                     std::uint32_t vertex_bytes,
                                     std::uint32_t index_count,
                                     void* user_data) = nullptr;
    void (*apply_defaults)(GraphicsDeviceRestoreState& state, void* user_data) = nullptr;
    GraphicsErrorFormatHooks error_hooks{};
    DeviceQueryHooks query_hooks{};
    void* user_data = nullptr;
};

struct DeviceSamplerBiasState {
    static constexpr std::size_t kSamplerCount = 16;

    GraphicsDevice* device_78 = nullptr;               // +0x78
    std::uint8_t enabled_9a8 = 0;                      // +0x9a8
    std::uint32_t sampler_bias_bits_9ac[kSamplerCount]{}; // +0x9ac..+0x9eb
};

struct DeviceSamplerBiasHooks {
    std::int32_t (*set_sampler_state)(GraphicsDevice* device,
                                      std::uint32_t sampler,
                                      std::uint32_t state_type,
                                      std::uint32_t value,
                                      void* user_data) = nullptr;
    void* user_data = nullptr;
};

// Decomp/native/window_mode.S: switches primary window between WS_POPUP fullscreen
// and WS_OVERLAPPEDWINDOW windowed mode, clamping windowed position to monitor work area.
void apply_window_mode(WindowModeState& window,
                       std::int32_t width,
                       std::int32_t height,
                       std::uint8_t fullscreen,
                       const WindowModeHooks& hooks = {});

// Decomp/native/window_dispatch.S (VA 0x48c6e0): Win32 window procedure binding
// CREATESTRUCT::lpCreateParams to GWL_USERDATA on WM_NCCREATE and dispatching to
// the bound object handler or DefWindowProc.
std::intptr_t dispatch_window_message(std::uint32_t hwnd,
                                      std::uint32_t message,
                                      std::uintptr_t wparam,
                                      std::uintptr_t lparam,
                                      const WindowDispatchHooks& hooks = {});

// Decomp/native/remove_registered.S (VA 0x4a23c0): locks wsGraphics critical section
// (+0xa84), removes the first matching listener pointer from +0xa78..+0xa7c, and unlocks.
void remove_registered_graphics_listener(GraphicsRegisteredList& list,
                                         void* listener,
                                         const GraphicsCriticalSectionHooks& hooks = {});

// Decomp/native/load_graphics.S (VA 0x4a2460): loads 36-byte "graphics.dat" unless
// Shift+Ctrl are held, validates dimensions <= 30000, unpacks flags and 12 channel values.
bool load_graphics_settings(GraphicsConfigState& state,
                            GraphicsSaveDevice* save_device,
                            GraphicsSaveDevice*& active_save_device,
                            const GraphicsLoadHooks& hooks = {});

// Decomp/native/save_graphics.S (VA 0x4a2640): ensures "graphics.dat" exists (creating
// 36 bytes if absent), packs display dimensions, flags, aux/scale values, and 12 channels,
// and writes the 36-byte record.
bool save_graphics_settings(const GraphicsConfigState& state,
                            GraphicsSaveDevice* save_device,
                            GraphicsSaveDevice*& active_save_device);

// Decomp/native/graphics_options.S (VA 0x4a27d0): parses "-fullscreen", "-windowpos",
// and "-window" substrings into wsGraphics window position and fullscreen state.
void apply_graphics_command_line_options(GraphicsCommandLineOptionsState& state,
                                         const char* command_line);

// Decomp/native/error_code_narrow_construct.S (VA 0x44f380): resolves an HRESULT/error
// code to its narrow text representation.
std::string format_graphics_error_code(std::int32_t error_code,
                                       const GraphicsErrorFormatHooks& hooks = {});

// Decomp/native/colour_targets.S (VA 0x4a5240): creates the two colour render-target
// textures/surfaces (+0x420..+0x42c) and depth-stencil surface (+0x430).
bool create_colour_targets(GraphicsRenderTargetsState& state,
                           const GraphicsErrorFormatHooks& hooks = {});

// Decomp/native/aux_target_b.S (VA 0x4a5850): optionally creates A8R8G8B8 auxiliary
// render-target B texture and surface (+0x444, +0x448) when flag +0xa5f is set.
bool create_aux_target_b(GraphicsRenderTargetsState& state,
                         const GraphicsErrorFormatHooks& hooks = {});

// Decomp/native/device_restore.S (VA 0x4a6560): restores manager, registered listeners,
// queries, render targets, scratch buffer, and cached defaults under the wsGraphics lock.
bool restore_graphics_device(GraphicsDeviceRestoreState& state,
                             const GraphicsDeviceRestoreHooks& hooks = {});

// Decomp/native/device_sampler_bias_update.S (VA 0x4adb10): updates cached sampler bias
// (+0x9ac) and forwards D3DSAMP_MIPMAPLODBIAS (8) when enabled (+0x9a8) and changed.
void update_device_sampler_bias(DeviceSamplerBiasState& state,
                                std::uint32_t sampler,
                                std::uint32_t unused_arg,
                                std::uint32_t value_bits,
                                const DeviceSamplerBiasHooks& hooks = {});

// ---------------------------------------------------------------------------
// Consolidated Viewport, Display Modes, Effect/Aux-A Targets, Frame Interval,
// Screenshot Capture, Target Dimensions, and Error/Startup Messaging (12)
// ---------------------------------------------------------------------------

inline constexpr float kViewportFitAspectRatio = 1.7777777910232544f; // 0xa065d0 (16/9)
inline constexpr float kViewportFitRoundingHalf = 0.5f;               // 0xa06508
inline constexpr std::uint32_t kFormatX8R8G8B8 = 0x16u;
inline constexpr std::uint32_t kDisplayModeMaxCount = 0x0aaaaaaau;
inline constexpr std::uint32_t kMultiSampleMinSamples = 2u;
inline constexpr std::uint32_t kMultiSampleCount = 15u;
inline constexpr float kFrameIntervalMsPerSecond = 1000.0f;           // 0xa0680c
inline constexpr float kFrameIntervalSampleCount = 10.0f;             // 0xa0675c
inline constexpr std::size_t kFrameIntervalWarmupPresents = 3u;
inline constexpr std::size_t kFrameIntervalMeasuredPresents = 10u;
inline constexpr std::uint32_t kLockFlagReadOnly = 0x10u;
inline constexpr std::uint16_t kBmpSignature = 0x4d42u;
inline constexpr std::uint32_t kBmpFileHeaderSize = 14u;
inline constexpr std::uint32_t kBmpInfoHeaderSize = 40u;
inline constexpr std::uint32_t kBmpPixelDataOffset = 0x36u;
inline constexpr std::uint32_t kBmpPixelsPerMeter96Dpi = 0xec4u;
inline constexpr std::uint32_t kBmpOpaqueAlphaMask = 0xff000000u;
inline constexpr std::uint32_t kFormatMessageSystemFlags = 0x1300u;
inline constexpr std::uint32_t kCodePageWindows1252 = 1252u;          // 0x4e4
inline constexpr std::uint32_t kMessageBoxIconError = 0x10u;
inline constexpr std::uint32_t kStartupMessageTitleId = 1u;

struct ViewportSizeState {
    std::int32_t scaled_height_294 = 0;     // +0x294 (fitted_height / 10 - 2)
    std::uint32_t requested_width_48c = 0;  // +0x48c
    std::uint32_t requested_height_490 = 0; // +0x490
    std::uint32_t viewport_width_494 = 0;   // +0x494
    std::uint32_t viewport_height_498 = 0;  // +0x498
    std::uint32_t viewport_x_49c = 0;       // +0x49c
    std::uint32_t viewport_y_4a0 = 0;       // +0x4a0
    std::uint8_t fit_aspect_4b8 = 0;        // +0x4b8
};

struct ViewportSizeHooks {
    void (*fit_dimensions_hook)(std::uint32_t& width,
                                std::uint32_t& height,
                                void* user_data) = nullptr;
    void* user_data = nullptr;
};

struct D3dDisplayMode {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::uint32_t refresh_rate = 0;
    std::uint32_t format = 0;
};
static_assert(sizeof(D3dDisplayMode) == 16, "D3dDisplayMode size mismatch");

struct Direct3D9;

struct Direct3D9Vtable {
    std::uint32_t (*get_adapter_mode_count)(Direct3D9* self,
                                            std::uint32_t adapter,
                                            std::uint32_t format) = nullptr;
    std::int32_t (*enum_adapter_modes)(Direct3D9* self,
                                       std::uint32_t adapter,
                                       std::uint32_t format,
                                       std::uint32_t mode_index,
                                       D3dDisplayMode* out_mode) = nullptr;
    std::int32_t (*get_adapter_display_mode)(Direct3D9* self,
                                             std::uint32_t adapter,
                                             D3dDisplayMode* out_mode) = nullptr;
    std::int32_t (*check_device_multisample_type)(Direct3D9* self,
                                                  std::uint32_t adapter,
                                                  std::uint32_t device_type,
                                                  std::uint32_t surface_format,
                                                  std::int32_t windowed,
                                                  std::uint32_t multisample_type,
                                                  std::uint32_t* out_quality) = nullptr;
};

struct Direct3D9 {
    const Direct3D9Vtable* vtable = nullptr;
    void* user_data = nullptr;
};

struct DisplayModesState {
    std::string error_54;                   // +0x54
    Direct3D9* d3d9_70 = nullptr;           // +0x70
    std::vector<DisplayMode> modes_27c;     // +0x27c..+0x284
    std::uint32_t multisample_mask_288 = 0; // +0x288
};

struct DisplayModesHooks {
    void (*length_error)(const char* message, void* user_data) = nullptr;
    void* user_data = nullptr;
};

struct GraphicsFrameIntervalState {
    std::uint32_t adapter_6c = 0;           // +0x6c
    Direct3D9* d3d9_70 = nullptr;           // +0x70
    GraphicsDevice* device_78 = nullptr;    // +0x78
    float frame_interval_4b4 = 0.0f;        // +0x4b4
    double qpc_ticks_per_unit_c00b50 = 1.0; // global 0xc00b50
};

struct GraphicsFrameIntervalHooks {
    std::int32_t (*query_performance_counter)(std::int64_t* out_counter,
                                              void* user_data) = nullptr;
    void* user_data = nullptr;
};

struct ScreenshotCaptureHooks {
    std::int32_t (*fopen_s)(void** out_file,
                            const char* filename,
                            const char* mode,
                            void* user_data) = nullptr;
    std::size_t (*fwrite)(const void* ptr,
                          std::size_t size,
                          std::size_t count,
                          void* file,
                          void* user_data) = nullptr;
    std::int32_t (*fflush)(void* file, void* user_data) = nullptr;
    std::int32_t (*fclose)(void* file, void* user_data) = nullptr;
    void (*cleanup_pending)(DevicePendingTargets& targets,
                            void* user_data) = nullptr;
    void* user_data = nullptr;
};

struct RenderTargetDimensions {
    static constexpr std::size_t kSlotCount = 23;
    static constexpr std::int32_t kFixedThumbnailWidth = 320;  // 0x140
    static constexpr std::int32_t kFixedThumbnailHeight = 180; // 0xb4

    std::int32_t base_width = 0;        // +0x08
    std::int32_t base_height = 0;       // +0x0c
    std::int32_t widths[kSlotCount]{};  // +0x1c..+0x77
    std::int32_t heights[kSlotCount]{}; // +0x78..+0xd3
};

struct GraphicsErrorMessageHooks {
    std::uint32_t (*format_message)(std::uint32_t flags,
                                    const void* source,
                                    std::uint32_t message_id,
                                    std::uint32_t language_id,
                                    char** out_buffer,
                                    std::uint32_t min_size,
                                    void* arguments,
                                    void* user_data) = nullptr;
    void (*local_free)(char* buffer, void* user_data) = nullptr;
    void* user_data = nullptr;
};

struct Cp1252WideHooks {
    std::int32_t (*multi_byte_to_wide_char)(std::uint32_t code_page,
                                            std::uint32_t flags,
                                            const char* multi_byte_str,
                                            std::int32_t cb_multi_byte,
                                            char16_t* wide_char_str,
                                            std::int32_t cch_wide_char,
                                            void* user_data) = nullptr;
    char16_t* (*allocate_array)(std::uint32_t bytes, void* user_data) = nullptr;
    void (*delete_array)(char16_t* ptr, void* user_data) = nullptr;
    void* user_data = nullptr;
};

struct StartupMessageService;

struct StartupMessageServiceVtable {
    const char16_t* (*get_wide_string)(StartupMessageService* self,
                                       std::uint32_t string_id) = nullptr; // +0x0c
};

struct StartupMessageService {
    const StartupMessageServiceVtable* vtable = nullptr;
    void* user_data = nullptr;
};

struct GraphicsStartupMessageHooks {
    Cp1252WideHooks cp1252_hooks{};
    StartupMessageService* (*get_service)(void* user_data) = nullptr;
    std::int32_t (*message_box_w)(std::uint32_t hwnd,
                                  const char16_t* text,
                                  const char16_t* caption,
                                  std::uint32_t type,
                                  void* user_data) = nullptr;
    void* user_data = nullptr;
};

// source-1887: floor-float (Decomp/native/floor_float.S, VA 0x426d20):
// widens float to binary64, applies floor(), and rounds back to binary32.
float floor_float(float value);

// Decomp/native/fit_dimensions.S (VA 0x4a1c30): fits (width, height) to 16:9 aspect ratio
// (0xa065d0) using floor_float(x + 0.5f) rounding.
void fit_dimensions(std::uint32_t& width, std::uint32_t& height);

// Decomp/native/viewport_size.S (VA 0x4a22e0): updates requested/fitted viewport dimensions,
// letterbox/pillarbox offsets (+0x49c/+0x4a0 and WindowState +0x14/+0x18), and scaled height (+0x294).
void set_viewport_size(ViewportSizeState& state,
                       std::uint32_t width,
                       std::uint32_t height,
                       WindowState* window_bfcc28 = nullptr,
                       const ViewportSizeHooks& hooks = {});

// Decomp/native/display_modes.S (VA 0x4a29d0): probes 2..16x multisample mask (+0x288)
// and enumerates D3DFMT_X8R8G8B8 display modes into +0x27c, setting error +0x54 if none found.
bool enumerate_display_modes(DisplayModesState& state,
                             std::uint32_t adapter,
                             std::uint32_t device_type,
                             std::uint32_t windowed_format,
                             std::uint32_t fullscreen_format,
                             std::uint32_t depth_format,
                             const DisplayModesHooks& hooks = {});

// Decomp/native/effect_target.S (VA 0x4a5530): optionally creates effect render-target
// texture (+0x434) and surface (+0x438) using effect_format_1fc when effect_enabled_4bc is set.
bool create_effect_target(GraphicsRenderTargetsState& state,
                          const GraphicsErrorFormatHooks& hooks = {});

// Decomp/native/aux_target_a.S (VA 0x4a56c0): optionally creates A8R8G8B8 auxiliary
// render-target A texture (+0x43c) and surface (+0x440) when aux_a_enabled_a5e is set.
bool create_aux_target_a(GraphicsRenderTargetsState& state,
                         const GraphicsErrorFormatHooks& hooks = {});

// Decomp/native/graphics_frame_interval.S (VA 0x4a5b00): computes frame interval in ms (+0x4b4)
// from adapter refresh rate (1000.0f / refresh_rate) or 3 warmup + 10 timed Present() calls.
void measure_graphics_frame_interval(GraphicsFrameIntervalState& state,
                                     const GraphicsFrameIntervalHooks& hooks = {});

// Decomp/native/screenshot_capture_write.S (VA 0x4a4fb0): reads back bound color surface,
// forces opaque alpha (0xff000000), writes bottom-up 32-bit BMP "capture_%d.bmp", flushes/closes,
// increments capture_index_c0d440, unlocks readback surface, and cleans up pending targets.
void write_screenshot_capture(DevicePendingTargets& targets,
                              std::uint32_t& capture_index_c0d440,
                              const ScreenshotCaptureHooks& hooks = {});

// Decomp/native/render_target_dimensions_initialize.S (VA 0x53d2d0): stores base dimensions
// (+0x08/+0x0c) and populates all 23 derived render-target (width, height) pairs (+0x1c/+0x78).
void initialize_render_target_dimensions(RenderTargetDimensions& dims,
                                         std::int32_t base_width,
                                         std::int32_t base_height);

// Decomp/native/graphics_error_message.S (VA 0x44f160): formats a Win32/Direct3D error code
// via FormatMessageA (0x1300) + LocalFree, falling back to "Unknown error 0x%08x (%d)".
std::string format_graphics_error_message(std::uint32_t error_code,
                                          const GraphicsErrorMessageHooks& hooks = {});

// Decomp/native/cp1252_wide_construct.S (VA 0x44f3e0): converts NUL-terminated Windows-1252
// text into a UTF-16 string via two-pass MultiByteToWideChar(1252, 0, ..., -1, ...).
std::u16string construct_cp1252_wide_string(const char* narrow_text,
                                            const Cp1252WideHooks& hooks = {});

// Decomp/native/graphics_startup_wide_message.S (VA 0x44f4f0): converts narrow startup error
// message to UTF-16, fetches localized title ID 1 from the service, and displays MessageBoxW(MB_ICONERROR).
void show_graphics_startup_wide_message(const std::string& narrow_message,
                                        const GraphicsStartupMessageHooks& hooks = {});

// ---------------------------------------------------------------------------
// Consolidated Graphics Startup, Manager Lock, Capabilities, Device Creation,
// Vertex Declarations, Shader Pair Creation, and Model Viewer Overlay (7)
// ---------------------------------------------------------------------------

inline constexpr std::uint32_t kGraphicsManagerVtable = 0x009fff28u;
inline constexpr std::uint32_t kGraphicsLockSpinCount = 0x80001000u;
inline constexpr std::uint32_t kGraphicsManagerPointerReserveCount = 0x100u;
inline constexpr std::uint32_t kGraphicsManagerRecord16ReserveCount = 0x18u;
inline constexpr std::uint32_t kGraphicsStartupVectorReserveCount = 0x400u;

inline constexpr std::uint32_t kD3dSdkVersion = 0x20u;
inline constexpr std::uint32_t kD3dDevTypeHal = 1u;
inline constexpr std::uint32_t kD3dUsageRenderTarget = 1u;
inline constexpr std::uint32_t kD3dUsageDepthStencil = 2u;
inline constexpr std::uint32_t kD3dRtypeSurface = 1u;
inline constexpr std::uint32_t kD3dRtypeTexture = 3u;
inline constexpr std::uint32_t kFormatR5G6B5 = 0x17u;
inline constexpr std::uint32_t kFormatX1R5G5B5 = 0x18u;
inline constexpr std::uint32_t kFormatA4R4G4B4 = 0x1au;
inline constexpr std::uint32_t kFormatA8 = 0x1cu;
inline constexpr std::uint32_t kFormatA2B10G10R10 = 0x1fu;
inline constexpr std::uint32_t kFormatG16R16 = 0x22u;
inline constexpr std::uint32_t kFormatA2R10G10B10 = 0x23u;
inline constexpr std::uint32_t kFormatA16B16G16R16 = 0x24u;
inline constexpr std::uint32_t kFormatL8 = 0x32u;
inline constexpr std::uint32_t kFormatA8L8 = 0x33u;
inline constexpr std::uint32_t kFormatA4L4 = 0x34u;
inline constexpr std::uint32_t kFormatD32 = 0x47u;
inline constexpr std::uint32_t kFormatD15S1 = 0x49u;
inline constexpr std::uint32_t kFormatD24S8 = 0x4bu;
inline constexpr std::uint32_t kFormatD24X8 = 0x4du;
inline constexpr std::uint32_t kFormatD24X4S4 = 0x4fu;
inline constexpr std::uint32_t kFormatD16 = 0x50u;
inline constexpr std::uint32_t kFormatL16 = 0x51u;
inline constexpr std::uint32_t kFormatR16F = 0x6fu;
inline constexpr std::uint32_t kFormatR32F = 0x72u;
inline constexpr std::uint32_t kD3dDevCapsHwTransformAndLight = 0x10000u;
inline constexpr std::uint32_t kD3dDevCapsPureDevice = 0x100000u;
inline constexpr std::uint32_t kD3dCreateSoftwareVertexProcessing = 0x20u;
inline constexpr std::uint32_t kD3dCreateHardwareVertexProcessing = 0x40u;
inline constexpr std::uint32_t kD3dCreatePureDevice = 0x10u;
inline constexpr std::uint32_t kD3dSwapEffectDiscard = 1u;

inline constexpr std::size_t kVertexDeclarationCount = 33u;
inline constexpr std::uint32_t kFallbackViewportWidth = 1280u;  // 0x500
inline constexpr std::uint32_t kFallbackViewportHeight = 720u;  // 0x2d0
inline constexpr std::uint32_t kScratchVertexBytes = 0x1000000u;
inline constexpr std::uint32_t kScratchIndexCount = 0x60000u;
inline constexpr std::uint32_t kD3dxDefaultNonPow2 = 0xfffffffeu;
inline constexpr std::uint32_t kD3dxDefault = 0xffffffffu;
inline constexpr std::uint32_t kD3dPoolDefault = 0u;
inline constexpr std::uint32_t kD3dPoolManaged = 1u;
inline constexpr std::uint32_t kEmbeddedBlankTextureVa = 0x00baaf88u;
inline constexpr std::uint32_t kEmbeddedBlankTextureSize = 0x15u;
inline constexpr std::uint32_t kEmbeddedDebugFontTextureVa = 0x00baafa0u;
inline constexpr std::uint32_t kEmbeddedDebugFontTextureSize = 0x1840u;
inline constexpr std::uint32_t kEmbeddedDebugBackingTextureVa = 0x00baacc8u;
inline constexpr std::uint32_t kEmbeddedDebugBackingTextureSize = 0x2c0u;

inline constexpr std::uint32_t kModelViewerBoneColumnRows = 69u; // 0x45
inline constexpr std::uint32_t kModelViewerBoneColumnWidth = 30u;
inline constexpr float kModelViewerBoneSphereRadius = 0.1f;      // 0x3dcccccd
inline constexpr std::uint32_t kModelViewerRenderStatsMask = 0xffffu;
inline constexpr std::uint32_t kModelViewerBtnTogglePause = 0x1u;
inline constexpr std::uint32_t kModelViewerBtnStepFrame = 0x2u;
inline constexpr std::uint32_t kModelViewerBtnToggleBoneNames = 0x4u;
inline constexpr std::uint32_t kModelViewerBtnToggleBones = 0x8u;
inline constexpr std::uint32_t kModelViewerBtnToggleRenderStats = 0x10u;

struct GraphicsManagerPointerVector {
    std::uint32_t* begin = nullptr;
    std::uint32_t* end = nullptr;
    std::uint32_t* capacity_end = nullptr;
};

// 0x264-byte graphics resource/render-target manager singleton ([0xbfcd0c]).
struct GraphicsManagerState {
    std::uint32_t vtable = 0;                                       // +0x00
    std::uint8_t flag_04 = 0;                                       // +0x04
    RenderTargetDimensions dims{};                                  // +0x08..+0xd3
    std::uint16_t word_10 = 0;                                      // +0x10
    std::uint32_t field_14 = 0;                                     // +0x14
    std::uint32_t field_18 = 0;                                     // +0x18
    std::uint32_t slots_d4[RenderTargetDimensions::kSlotCount]{};   // +0xd4..+0x12f
    std::uint32_t slots_130[RenderTargetDimensions::kSlotCount]{};  // +0x130..+0x18b
    std::uint32_t fields_18c[12]{};                                 // +0x18c..+0x1bb
    std::uint8_t flag_1bc = 0;                                      // +0x1bc
    GraphicsSlot16Vector records_1c0{};                             // +0x1c0..+0x1cb
    std::uint32_t sentinel_1cc[12]{};                               // +0x1cc..+0x1fb
    GraphicsManagerPointerVector ptrs_1fc{};                        // +0x1fc..+0x207
    void* lock_208 = nullptr;                                       // +0x208 (CRITICAL_SECTION)
    GraphicsManagerPointerVector ptrs_220{};                        // +0x220..+0x22b
    GraphicsManagerPointerVector ptrs_22c{};                        // +0x22c..+0x237
    std::uint32_t extra_238[9]{};                                   // +0x238..+0x25b
    std::uint32_t field_25c = 0;                                    // +0x25c
    std::uint32_t field_260 = 0;                                    // +0x260
};

struct GraphicsManagerLockInitHooks {
    void (*initialize_critical_section_and_spin_count)(void* lock,
                                                       std::uint32_t spin_count,
                                                       void* user_data) = nullptr;
    void (*reserve_u32_vector)(GraphicsManagerPointerVector& vec,
                               std::uint32_t capacity,
                               void* user_data) = nullptr;
    void (*reserve_slot16_vector)(GraphicsSlot16Vector& vec,
                                  std::uint32_t capacity,
                                  void* user_data) = nullptr;
    void* user_data = nullptr;
};

struct ShaderPairCreateHooks {
    std::int32_t (*create_vertex_shader)(GraphicsDevice* device,
                                         const void* bytecode,
                                         ComResource** out_shader,
                                         void* user_data) = nullptr;
    std::int32_t (*create_pixel_shader)(GraphicsDevice* device,
                                        const void* bytecode,
                                        ComResource** out_shader,
                                        void* user_data) = nullptr;
    std::int32_t (*get_shader_constant_table)(const void* bytecode,
                                              ComResource** out_table,
                                              void* user_data) = nullptr;
    void* user_data = nullptr;
};

struct GraphicsCapabilitiesState {
    std::string error_54;                   // +0x54
    std::uint32_t adapter_6c = 0;           // +0x6c
    Direct3D9* d3d9_70 = nullptr;           // +0x70
    DeviceCapsState caps_state{};           // +0x54/+0xbc/+0xd8/+0xdc/+0x144/+0x14c/+0x170
    std::uint32_t dev_caps_9c = 0;          // +0x9c (D3DCAPS9::DevCaps)
    std::uint32_t max_anisotropy_ec = 0;    // +0xec (D3DCAPS9::MaxAnisotropy)
    std::uint32_t device_type_1b0 = 0;      // +0x1b0
    std::uint32_t behavior_flags_1b4 = 0;   // +0x1b4
    std::uint32_t backbuffer_format_1c0 = 0;// +0x1c0
    std::uint32_t backbuffer_count_1c4 = 0; // +0x1c4
    std::uint32_t multisample_quality_1cc = 0; // +0x1cc
    std::uint32_t swap_effect_1d0 = 0;      // +0x1d0
    std::uint32_t focus_window_1d4 = 0;     // +0x1d4
    std::uint32_t enable_auto_depth_stencil_1dc = 0; // +0x1dc
    std::uint32_t depth_format_1e0 = 0;     // +0x1e0
    std::uint32_t presentation_interval_1ec = 0; // +0x1ec
    std::uint32_t intensity_format_1f0 = 0; // +0x1f0
    std::uint32_t intensity_alpha_format_1f4 = 0; // +0x1f4
    std::uint32_t colour_format_1f8 = 0;    // +0x1f8
    std::uint32_t effect_format_1fc = 0;    // +0x1fc
    std::uint32_t multisample_type_200 = 0; // +0x200
    std::uint8_t has_stencil_208 = 0;       // +0x208
    D3dDisplayMode adapter_mode_26c{};      // +0x26c..+0x27b
    std::vector<DisplayMode> modes_27c;     // +0x27c..+0x284
    std::uint32_t multisample_mask_288 = 0; // +0x288
    std::uint8_t effect_enabled_4bc = 0;    // +0x4bc
    std::uint8_t prefer_16bit_4be = 0;      // +0x4be
    std::uint32_t max_anisotropy_9a4 = 0;   // +0x9a4
};

struct GraphicsCapabilitiesHooks {
    void* (*get_module_handle_a)(const char* module_name, void* user_data) = nullptr;
    Direct3D9* (*direct3d_create9)(std::uint32_t sdk_version, void* user_data) = nullptr;
    std::uint32_t (*get_last_error)(void* user_data) = nullptr;
    void (*release_d3d9)(Direct3D9* d3d9, void* user_data) = nullptr;
    std::int32_t (*check_device_format)(Direct3D9* d3d9,
                                        std::uint32_t adapter,
                                        std::uint32_t device_type,
                                        std::uint32_t adapter_format,
                                        std::uint32_t usage,
                                        std::uint32_t rtype,
                                        std::uint32_t check_format,
                                        void* user_data) = nullptr;
    std::int32_t (*check_depth_stencil_match)(Direct3D9* d3d9,
                                              std::uint32_t adapter,
                                              std::uint32_t device_type,
                                              std::uint32_t adapter_format,
                                              std::uint32_t render_target_format,
                                              std::uint32_t depth_stencil_format,
                                              void* user_data) = nullptr;
    std::int32_t (*get_device_caps)(Direct3D9* d3d9,
                                    std::uint32_t adapter,
                                    std::uint32_t device_type,
                                    GraphicsCapabilitiesState& out_caps,
                                    void* user_data) = nullptr;
    bool (*check_minimum_caps_hook)(GraphicsCapabilitiesState& state,
                                    std::uint8_t* force_sw_vertex,
                                    void* user_data) = nullptr;
    bool (*enumerate_display_modes_hook)(GraphicsCapabilitiesState& state,
                                         std::uint32_t adapter,
                                         std::uint32_t device_type,
                                         std::uint32_t windowed_format,
                                         std::uint32_t fullscreen_format,
                                         std::uint32_t depth_format,
                                         void* user_data) = nullptr;
    GraphicsErrorMessageHooks error_message_hooks{};
    GraphicsErrorFormatHooks error_format_hooks{};
    MinimumCapsHooks minimum_caps_hooks{};
    DisplayModesHooks display_modes_hooks{};
    void* user_data = nullptr;
};

struct VertexElement9 {
    std::uint16_t stream = 0;
    std::uint16_t offset = 0;
    std::uint8_t type = 0;
    std::uint8_t method = 0;
    std::uint8_t usage = 0;
    std::uint8_t usage_index = 0;
};
static_assert(sizeof(VertexElement9) == 8, "VertexElement9 size mismatch");

struct VertexDeclarationsState {
    std::string error_54;
    GraphicsDevice* device_78 = nullptr;
    ComResource* declarations_298[kVertexDeclarationCount]{};
    std::uint32_t strides_31c[kVertexDeclarationCount]{};
};

struct VertexDeclarationsHooks {
    std::int32_t (*create_vertex_declaration)(GraphicsDevice* device,
                                              const VertexElement9* elements,
                                              ComResource** out_decl,
                                              void* user_data) = nullptr;
    void (*destroy_device_hook)(VertexDeclarationsState& state, void* user_data) = nullptr;
    GraphicsErrorFormatHooks error_hooks{};
    void* user_data = nullptr;
};

struct D3dDisplayModeEx {
    std::uint32_t size = 0;
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::uint32_t refresh_rate = 0;
    std::uint32_t format = 0;
    std::uint32_t scanline_ordering = 0;
};
static_assert(sizeof(D3dDisplayModeEx) == 24, "D3dDisplayModeEx size mismatch");

struct PresentParameters56 {
    std::uint32_t backbuffer_width = 0;          // +0x1b8
    std::uint32_t backbuffer_height = 0;         // +0x1bc
    std::uint32_t backbuffer_format = 0;         // +0x1c0
    std::uint32_t backbuffer_count = 0;          // +0x1c4
    std::uint32_t multisample_type = 0;          // +0x1c8
    std::uint32_t multisample_quality = 0;       // +0x1cc
    std::uint32_t swap_effect = 0;               // +0x1d0
    std::uint32_t focus_window = 0;              // +0x1d4
    std::uint32_t windowed = 0;                  // +0x1d8
    std::uint32_t enable_auto_depth_stencil = 0; // +0x1dc
    std::uint32_t auto_depth_stencil_format = 0; // +0x1e0
    std::uint32_t flags = 0;                     // +0x1e4
    std::uint32_t fullscreen_refresh_rate = 0;   // +0x1e8
    std::uint32_t presentation_interval = 0;     // +0x1ec
};
static_assert(sizeof(PresentParameters56) == 56, "PresentParameters56 size mismatch");

struct GraphicsDeviceCreateState {
    std::string error_54;
    std::uint32_t adapter_6c = 0;
    Direct3D9* d3d9_70 = nullptr;
    Direct3D9* d3d9ex_74 = nullptr;
    GraphicsDevice* device_78 = nullptr;
    GraphicsDevice* device_ex_7c = nullptr;
    std::uint8_t flag_9e = 0;
    std::uint32_t device_type_1b0 = 0;
    std::uint32_t behavior_flags_1b4 = 0;
    PresentParameters56 present_params{};
    ComResource* blank_texture_204 = nullptr;
    ScratchBuffer scratch_214{};
    ComResource* debug_font_texture_28c = nullptr;
    ComResource* debug_backing_texture_290 = nullptr;
    std::uint8_t fullscreen_4bf = 0;
    GraphicsRenderTargetsState* render_targets = nullptr;
    VertexDeclarationsState* vertex_decls = nullptr;
    DeviceCachedState* cached_state = nullptr;
    DeviceQueryState* query_state = nullptr;
};

struct GraphicsDeviceCreateHooks {
    std::int32_t (*create_device_ex)(Direct3D9* d3d9ex,
                                     std::uint32_t adapter,
                                     std::uint32_t device_type,
                                     std::uint32_t focus_window,
                                     std::uint32_t behavior_flags,
                                     PresentParameters56* present_params,
                                     D3dDisplayModeEx* fullscreen_display_mode,
                                     GraphicsDevice** out_device_ex,
                                     void* user_data) = nullptr;
    std::int32_t (*create_device)(Direct3D9* d3d9,
                                  std::uint32_t adapter,
                                  std::uint32_t device_type,
                                  std::uint32_t focus_window,
                                  std::uint32_t behavior_flags,
                                  PresentParameters56* present_params,
                                  GraphicsDevice** out_device,
                                  void* user_data) = nullptr;
    void (*set_viewport_size)(GraphicsDeviceCreateState& state,
                              std::uint32_t width,
                              std::uint32_t height,
                              void* user_data) = nullptr;
    void (*build_presentation_parameters)(GraphicsDeviceCreateState& state,
                                          void* user_data) = nullptr;
    bool (*create_colour_targets_hook)(GraphicsDeviceCreateState& state,
                                       void* user_data) = nullptr;
    bool (*create_effect_target_hook)(GraphicsDeviceCreateState& state,
                                      void* user_data) = nullptr;
    std::int32_t (*allocate_scratch)(ScratchBuffer& buffer,
                                     GraphicsDevice* device,
                                     std::uint8_t dynamic,
                                     std::uint32_t vertex_bytes,
                                     std::uint32_t index_count,
                                     void* user_data) = nullptr;
    bool (*create_vertex_declarations_hook)(GraphicsDeviceCreateState& state,
                                            void* user_data) = nullptr;
    std::int32_t (*create_texture_from_memory_ex)(GraphicsDevice* device,
                                                  std::uint32_t data_va,
                                                  std::uint32_t data_size,
                                                  std::uint32_t width,
                                                  std::uint32_t height,
                                                  std::uint32_t mip_levels,
                                                  std::uint32_t usage,
                                                  std::uint32_t format,
                                                  std::uint32_t pool,
                                                  std::uint32_t filter,
                                                  std::uint32_t mip_filter,
                                                  std::uint32_t color_key,
                                                  ComResource** out_texture,
                                                  void* user_data) = nullptr;
    void (*create_queries_hook)(GraphicsDeviceCreateState& state, void* user_data) = nullptr;
    void (*reset_defaults_hook)(GraphicsDeviceCreateState& state, void* user_data) = nullptr;
    void (*destroy_device_hook)(GraphicsDeviceCreateState& state, void* user_data) = nullptr;
    GraphicsErrorFormatHooks error_hooks{};
    VertexDeclarationsHooks vertex_decls_hooks{};
    DeviceQueryHooks query_hooks{};
    void* user_data = nullptr;
};

struct GraphicsStartupGlobals {
    GraphicsShutdownVector* vector_bfcd18 = nullptr;
    void* shader_manager_bfcd04 = nullptr;
    GraphicsManagerState* manager_bfcd0c = nullptr;
    void* object_bfcd00 = nullptr;
    ShutdownBufferRecords* shutdown_buffers_bfcc70 = nullptr;
    void* object_bfcd10 = nullptr;
    WindowState* window_bfcc28 = nullptr;
    std::uint32_t window_field_24 = 0;
    std::uint16_t window_word_28 = 0;
    std::uint8_t window_active_2a = 0;
};

struct GraphicsStartupState {
    std::uint8_t shutting_down_50 = 1;
    std::string error_54;
    GraphicsDevice* device_78 = nullptr;
    std::uint32_t backbuffer_width_1b8 = 0;
    std::uint32_t backbuffer_height_1bc = 0;
    std::int32_t window_pos_x_20c = 0;
    std::int32_t window_pos_y_210 = 0;
    GraphicsDevice* worker_device_3a0 = nullptr;
    std::uint32_t worker_thread_id_3a4 = 0;
    std::uint8_t flushing_414 = 0;
    std::uint32_t handles_458[4]{};
    std::uint32_t requested_width_48c = 0;
    std::uint32_t requested_height_490 = 0;
    std::uint8_t fullscreen_4bf = 0;
    std::uint32_t startup_qpc_low_4c0 = 0;
};

struct GraphicsStartupHooks {
    std::uint32_t (*create_event)(std::int32_t manual_reset,
                                  std::int32_t initial_state,
                                  void* user_data) = nullptr;
    GraphicsShutdownVector* (*allocate_vector_bfcd18)(std::uint32_t reserve_count,
                                                      void* user_data) = nullptr;
    void* (*create_shader_manager_bfcd04)(void* user_data) = nullptr;
    GraphicsManagerState* (*create_manager_bfcd0c)(void* user_data) = nullptr;
    void* (*create_object_bfcd00)(void* user_data) = nullptr;
    ShutdownBufferRecords* (*allocate_shutdown_buffers_bfcc70)(void* user_data) = nullptr;
    void* (*create_object_bfcd10)(void* user_data) = nullptr;
    bool (*probe_capabilities)(GraphicsStartupState& state, void* user_data) = nullptr;
    WindowState* (*allocate_window_bfcc28)(void* user_data) = nullptr;
    void (*set_viewport_size)(GraphicsStartupState& state,
                              std::uint32_t width,
                              std::uint32_t height,
                              void* user_data) = nullptr;
    void (*load_graphics_settings)(GraphicsStartupState& state, void* user_data) = nullptr;
    void (*apply_command_line_options)(GraphicsStartupState& state,
                                       const char* command_line,
                                       void* user_data) = nullptr;
    void (*build_presentation_parameters)(GraphicsStartupState& state,
                                          void* user_data) = nullptr;
    const char16_t* (*get_localized_title)(void* user_data) = nullptr;
    bool (*create_primary_window)(WindowState* window,
                                  std::uint32_t instance,
                                  std::int32_t x,
                                  std::int32_t y,
                                  std::uint32_t width,
                                  std::uint32_t height,
                                  std::uint8_t fullscreen,
                                  const char16_t* title,
                                  std::int32_t show_cmd,
                                  void* user_data) = nullptr;
    bool (*create_device)(GraphicsStartupState& state, void* user_data) = nullptr;
    void (*cleanup_window)(WindowState* window, void* user_data) = nullptr;
    void (*destroy_device)(GraphicsStartupState& state, void* user_data) = nullptr;
    std::uint32_t (*get_current_thread_id)(void* user_data) = nullptr;
    void (*initialize_target_dims)(GraphicsManagerState* manager,
                                   std::int32_t width,
                                   std::int32_t height,
                                   void* user_data) = nullptr;
    bool (*setup_shaders)(void* shader_manager, void* user_data) = nullptr;
    void (*flush_worker_resources)(GraphicsStartupState& state, void* user_data) = nullptr;
    void (*measure_frame_interval)(GraphicsStartupState& state, void* user_data) = nullptr;
    std::int32_t (*query_performance_counter)(std::int64_t* out_counter,
                                              void* user_data) = nullptr;
    void (*show_startup_message)(const std::string& narrow_message,
                                 void* user_data) = nullptr;
    GraphicsManagerLockInitHooks manager_lock_hooks{};
    GraphicsStartupMessageHooks message_hooks{};
    void* user_data = nullptr;
};

struct ModelViewerBoneEntry {
    std::uint32_t header_00 = 0;
    char name_04[0x44]{};
    float position_48[3]{};
};
static_assert(sizeof(ModelViewerBoneEntry) == 0x54, "ModelViewerBoneEntry size mismatch");

struct ModelViewerAnimationTrack {
    float current_time_10 = 0.0f;
    std::uint32_t frame_count_14 = 0;
    std::uint8_t paused_2a = 0;
};

struct ModelViewerAnimationResource {
    std::uint32_t ref_count = 1;
    ModelViewerAnimationTrack** tracks_begin = nullptr;
    ModelViewerAnimationTrack** tracks_end = nullptr;
    void (*destroy)(ModelViewerAnimationResource* self, std::uint32_t flags) = nullptr;
    void* user_data = nullptr;
};

struct ModelViewerModel {
    void* handle_24 = nullptr;
};

struct ModelViewerOverlayState {
    ModelViewer viewer{}; // elapsed (+0x6c), transform (+0xb8), hide_diagnostics / show_bone_names (+0x138)
    ModelViewerModel* model_08 = nullptr;
    ModelViewerBoneEntry* bones_begin_12c = nullptr;
    ModelViewerBoneEntry* bones_end_130 = nullptr;
    std::uint8_t show_bones_139 = 0;
    std::uint8_t show_render_stats_13a = 0;
};

struct ModelViewerOverlayDebugOutput {
    std::uint32_t stats_mask_0c = 0;
    bool (*get_model_bounds)(ModelViewerOverlayDebugOutput* self,
                             void* model_handle,
                             float out_bounds[3],
                             float out_aux[3],
                             std::uint32_t flag,
                             void* user_data) = nullptr;
    void (*print_line)(ModelViewerOverlayDebugOutput* self,
                       std::int32_t x,
                       std::int32_t y,
                       std::int32_t colour,
                       const char* formatted_text,
                       const char* raw_fmt,
                       void* user_data) = nullptr;
    void* user_data = nullptr;
};

struct ModelViewerOverlayHooks {
    ModelViewerOverlayDebugOutput* (*get_debug_output)(void* user_data) = nullptr;
    void (*update_transform)(ModelViewer& viewer, void* user_data) = nullptr;
    ModelViewerHooks transform_hooks{};
    const char* (*get_model_name)(void* model_handle, void* user_data) = nullptr;
    ModelViewerAnimationResource* (*acquire_animation)(ModelViewerModel* model,
                                                       void* user_data) = nullptr;
    bool (*controller_button_pressed)(std::uint32_t controller_index,
                                      std::uint32_t button_mask,
                                      void* user_data) = nullptr;
    void (*debug_draw_set_color)(const float (&rgba)[4], void* user_data) = nullptr;
    void (*debug_draw_sphere)(const float (&position)[3], float radius, void* user_data) = nullptr;
    void* user_data = nullptr;
};

// Decomp/native/graphics_lock_initialize.S (VA 0x536340..0x5365f7): constructs the
// 0x264-byte graphics resource/render-target manager ([0xbfcd0c]), initializing its
// critical section with spin count 0x80001000, reserving pointer/record vectors,
// zeroing 23 render-target slots, and filling 12 sentinel dwords (0xffffffff).
GraphicsManagerState* initialize_graphics_manager_lock(
    GraphicsManagerState& manager,
    const GraphicsManagerLockInitHooks& hooks = {});

// Decomp/native/shader_pair_create.S (VA 0x52d840..0x52d8fd): creates vertex shader,
// vertex constant table, pixel shader, and pixel constant table into a ShaderRecord,
// releasing partial COM resources in reverse order on failure.
bool create_shader_pair(ShaderRecord& record,
                        GraphicsDevice* device,
                        const void* vertex_bytecode,
                        const void* pixel_bytecode,
                        const ShaderPairCreateHooks& hooks = {});

// Decomp/native/graphics_capabilities.S (VA 0x4a2be0..0x4a33ef): creates IDirect3D9,
// queries adapter mode and caps, selects backbuffer/intensity/intensity+alpha/ARGB/
// depth-stencil formats, enumerates display modes, validates MSAA, and computes
// vertex-processing behavior flags.
bool probe_graphics_capabilities(GraphicsCapabilitiesState& state,
                                 const GraphicsCapabilitiesHooks& hooks = {});

// Returns the static D3DVERTEXELEMENT9 array for declaration index 0..32 (or nullptr if out of range).
const VertexElement9* get_vertex_declaration_elements(std::size_t index);

// Decomp/native/vertex_declarations.S (VA 0x4a3a40..0x4a4c43): writes all 33 vertex
// strides (+0x31c..+0x39c) and creates all 33 IDirect3DVertexDeclaration9 objects (+0x298..+0x318).
bool create_vertex_declarations(VertexDeclarationsState& state,
                                const VertexDeclarationsHooks& hooks = {});

// Decomp/native/device_create.S (VA 0x4a3630..0x4a3a33): creates IDirect3DDevice9(Ex)
// with 1280x720 windowed fallback retry, creates colour/effect targets, scratch buffer,
// 33 vertex declarations, 3 embedded D3DX textures, queries, and cached device defaults.
bool create_graphics_device(GraphicsDeviceCreateState& state,
                            const WindowState& window_bfcc28,
                            const GraphicsDeviceCreateHooks& hooks = {});

// Decomp/native/graphics_startup.S (VA 0x4a0480..0x4a08d6): orchestrates wsGraphics
// startup events, singletons, capabilities probe, window creation, device creation,
// render-target dimensions, shader setup, frame-interval measurement, and error dialogs.
bool startup_graphics(GraphicsStartupState& state,
                      GraphicsStartupGlobals& globals,
                      std::uint32_t instance,
                      const char* command_line,
                      std::int32_t show_cmd,
                      const GraphicsStartupHooks& hooks = {});

// Decomp/native/model_viewer_overlay_text.S (VA 0x43f800..0x43fc5c): updates elapsed
// time and transform, renders Model Viewer HUD / bone names / bone spheres, processes
// controller toggles (pause, step, bone names, bones, render stats), and releases animation ref.
void update_model_viewer_overlay(ModelViewerOverlayState& state,
                                 std::int32_t tick_count,
                                 float tick_scale,
                                 const ModelViewerOverlayHooks& hooks = {});

// ---------------------------------------------------------------------------
// Consolidated Device Release, Record24 Vector Growth/Insertion, Texture
// Resource Flush, and EADB Model Asset Setup (6)
// ---------------------------------------------------------------------------

inline constexpr std::uint32_t kDdsMagic = 0x20534444u;        // "DDS "
inline constexpr std::uint32_t kPngSignatureLo = 0x474e5089u;  // \x89PNG
inline constexpr std::uint32_t kPngSignatureHi = 0x0a1a0a0du;  // \r\n\x1a\n
inline constexpr std::uint32_t kDdsCaps2CubeMap = 0x200u;      // DDSCAPS2_CUBEMAP
inline constexpr std::uint32_t kEadbMagic = 0x42444145u;       // "EADB"
inline constexpr std::uint32_t kEadbVersion = 0x26u;
inline constexpr float kEadbHalfExtentScale = 0.5f;            // 0xa06508

struct GraphicsReleasable;

struct GraphicsReleasableVtable {
    void (*on_device_lost)(GraphicsReleasable* self) = nullptr; // +0x04
};

struct GraphicsReleasable {
    const GraphicsReleasableVtable* vtable = nullptr;
    void* user_data = nullptr;
};

struct GraphicsDeviceReleaseState {
    DeviceResources resources{};                             // +0x7c, +0x214..+0x22c, +0x420..+0x484
    DeviceTextureCache* texture_cache = nullptr;             // cleared via 0x4add20
    std::uint8_t device_lost_a74 = 0;                        // +0xa74 (set to 1 on completion)
    GraphicsReleasable** registered_begin_a78 = nullptr;     // +0xa78
    GraphicsReleasable** registered_end_a7c = nullptr;       // +0xa7c
    void* lock_a84 = nullptr;                                // +0xa84 (CRITICAL_SECTION)
    GraphicsReleasable* manager_bfcd0c = nullptr;            // [0xbfcd0c]
};

struct GraphicsDeviceReleaseHooks {
    GraphicsCriticalSectionHooks lock_hooks{};
    void (*clear_texture_cache)(GraphicsDeviceReleaseState& state, void* user_data) = nullptr;
    void (*release_queries)(DeviceResources& device, void* user_data) = nullptr;
    void* user_data = nullptr;
};

struct Record24VectorHooks {
    GraphicsVectorHooks storage_hooks{};
    void (*length_error)(const char* message, void* user_data) = nullptr;
    void (*reallocate_override)(Record24Vector& vec,
                                std::uint32_t new_capacity,
                                void* user_data) = nullptr;
    void* user_data = nullptr;
};

struct TextureSlotTarget {
    std::uint32_t header_00 = 0;
    std::uint32_t header_04 = 0;
    ComResource* texture_08 = nullptr; // +0x08
};

// Portable 64-bit representation of the 24-byte texture flush queue record
// processed by Decomp/native/resource_manager_flush.S (VA 0x542f80).
struct TextureFlushRecord {
    TextureSlotTarget* target = nullptr;    // +0x00
    ComResource* obsolete_com = nullptr;    // +0x04
    const std::uint8_t* payload = nullptr;  // +0x08
    std::uint32_t payload_size = 0;         // +0x0c
    std::uint32_t delay_frames = 0;         // +0x10
    std::uint32_t field_14 = 0;             // +0x14
};

struct TextureResourceManagerState {
    GraphicsDevice* device_00 = nullptr;                // +0x00
    void* inner_lock_08 = nullptr;                      // +0x08 (producer CRITICAL_SECTION)
    void* outer_lock_20 = nullptr;                      // +0x20 (queue CRITICAL_SECTION)
    std::vector<TextureFlushRecord> incoming_records_38; // +0x38..+0x43
    std::vector<ComResource*> incoming_releases_44;      // +0x44..+0x4f
    std::vector<TextureFlushRecord> active_records_50;   // +0x50..+0x5b
    std::vector<ComResource*> active_releases_5c;        // +0x5c..+0x67
    std::vector<TextureFlushRecord> retained_records_68; // +0x68..+0x73
    std::uint8_t shutting_down_74 = 0;                  // +0x74 (wsGraphics +0x414)
    GraphicsDevice* graphics_device_ex_7c = nullptr;    // [0xbfcc44]+0x7c (null => MANAGED pool)
};

struct TextureResourceFlushHooks {
    GraphicsCriticalSectionHooks lock_hooks{};
    std::int32_t (*create_cube_texture_from_memory)(GraphicsDevice* device,
                                                    const void* src_data,
                                                    std::uint32_t src_data_size,
                                                    ComResource** out_cube_texture,
                                                    void* user_data) = nullptr;
    std::int32_t (*create_texture_from_memory_ex)(GraphicsDevice* device,
                                                  const void* src_data,
                                                  std::uint32_t src_data_size,
                                                  std::uint32_t width,
                                                  std::uint32_t height,
                                                  std::uint32_t mip_levels,
                                                  std::uint32_t usage,
                                                  std::uint32_t format,
                                                  std::uint32_t pool,
                                                  std::uint32_t filter,
                                                  std::uint32_t mip_filter,
                                                  std::uint32_t color_key,
                                                  void* src_info,
                                                  void* palette,
                                                  ComResource** out_texture,
                                                  void* user_data) = nullptr;
    void* user_data = nullptr;
};

// Subset of the EADB model resource object populated by Decomp/native/eadb_setup.S
// (VA 0x5249a0). Raw binary header offsets follow the original 32-bit file format.
struct EadbModelState {
    const std::uint8_t* raw_data_3c = nullptr;          // +0x3c
    const std::uint8_t* header_44 = nullptr;            // +0x44
    const std::uint8_t* section_48 = nullptr;           // +0x48 (base + header[+0x44])
    const std::uint8_t* optional_section_4c = nullptr;  // +0x4c (base + header[+0x48] if [0x10]!=0)
    const std::uint8_t* section_50 = nullptr;           // +0x50 (base + header[+0x54])
    const std::uint8_t* section_54 = nullptr;           // +0x54 (base + header[+0x4c])
    const std::uint8_t* section_58 = nullptr;           // +0x58 (base + header[+0x58])
    const std::uint8_t* section_5c = nullptr;           // +0x5c (base + header[+0x5c])
    const std::uint8_t* section_60 = nullptr;           // +0x60 (base + header[+0x60])
    std::uint8_t* visibility_bits_64 = nullptr;         // +0x64 (alloc ((count_14>>3)+1), 0xff)
    std::uint32_t field_68 = 0;                         // +0x68 (header[+0x7c])
    float bounding_radius_6c = 0.0f;                    // +0x6c (sqrt(||half_extents||^2))
};

struct EadbSetupHooks {
    void* (*allocate_bytes)(std::size_t bytes, void* user_data) = nullptr;
    void* (*memset_bytes)(void* dst, int value, std::size_t bytes, void* user_data) = nullptr;
    float (*sqrt_float)(float value, void* user_data) = nullptr;
    void* user_data = nullptr;
};

// Decomp/native/device_release.S (VA 0x4a6330..0x4a6551): skips when device_ex_7c is
// non-null; otherwise clears texture cache (0x4add20), locks +0xa84, notifies registered
// listeners (+0xa78..+0xa7c) and manager ([0xbfcd0c]) via vtable +0x04, releases queries
// (0x4a4d20), colour/depth/effect/aux/scratch COM pointers in exact load-before-clear order,
// zeroes +0x220..+0x22c, sets device_lost_a74 = 1, and unlocks +0xa84.
void release_graphics_device(GraphicsDeviceReleaseState& state,
                             const GraphicsDeviceReleaseHooks& hooks = {});

// Decomp/native/record24_reallocate.S (VA 0x4b2840..0x4b28d0): allocates storage for
// new_capacity 24-byte records, copies [begin, end) via copy_record24_range (0x4b3e40),
// deletes old non-null storage, and updates begin/end/capacity_end.
void reallocate_record24_vector(Record24Vector& vec,
                                std::uint32_t new_capacity,
                                const GraphicsVectorHooks& hooks = {});

// Decomp/native/record24_ensure_spare.S (VA 0x4b28d0..0x4b2962): ensures at least one
// spare 24-byte record slot, invoking length_error("vector<T> too long") on overflow and
// growing capacity by 1.5x (clamped to required) via reallocate_record24_vector (0x4b2840).
void ensure_record24_spare(Record24Vector& vec,
                           std::uint32_t unused_arg = 0u,
                           const Record24VectorHooks& hooks = {});

// Decomp/native/record24_insert_range.S (VA 0x5433a0..0x5434ed): inserts [first, last)
// of 24-byte records at pos into vec via reallocation (0x543310/0x543360/0x4b3e40) or
// in-place append + GCD-cycle rotation (0x4b3e40/0x5434f0).
void insert_record24_range(Record24Vector& vec,
                           std::uint8_t* pos,
                           const void* first,
                           const void* last,
                           const Record24VectorHooks& hooks = {});

// Decomp/native/resource_manager_flush.S (VA 0x542f80..0x5431ba): swaps pending texture
// upload & COM-release queues under outer/inner locks, deduplicates retained payloads,
// merges retained entries, requeues delayed entries, uploads DDS/PNG/other textures via
// D3DXCreateCubeTextureFromFileInMemory or D3DXCreateTextureFromFileInMemoryEx, releases
// obsolete & queued COM handles, clears active queues, and releases outer lock.
void flush_texture_resource_manager(TextureResourceManagerState& state,
                                    const TextureResourceFlushHooks& hooks = {});

// Decomp/native/eadb_setup.S (VA 0x5249a0): validates EADB magic ("EADB") and version
// (0x26) plus non-zero header counts, resolves 7 section pointers, allocates and 0xff-fills
// the visibility bitset, copies field +0x7c, and computes half-extent bounding sphere radius.
bool setup_eadb_model(EadbModelState& model, const EadbSetupHooks& hooks = {});

// ---------------------------------------------------------------------------
// Consolidated Shader Common Parameters & Shader Finalize (2)
// ---------------------------------------------------------------------------

inline constexpr std::size_t kShaderCommonParameterCount = 16u;
inline constexpr std::size_t kShaderFinalizeCount = 256u;
inline constexpr std::size_t kShaderFinalizePrefixCopyCount = 11u;  // 0x0b
inline constexpr std::size_t kShaderFinalizeRangeFillStart = 11u;
inline constexpr std::size_t kShaderFinalizeRangeFillCount = 269u;  // 0x10d
inline constexpr std::size_t kShaderFinalizeOverrideCount = 54u;

struct ShaderCommonParameterHooks {
    ParameterHandle (*lookup_parameter)(ConstantTable* table,
                                        const char* name,
                                        void* user_data) = nullptr;
    void* user_data = nullptr;
};

// Decomp/native/shader_common_parameters.S (VA 0x542230..0x542335):
// Runs the 16 ordered lookup_shader_parameter (0x542340) calls into common_handles[0..15]
// (+0x18..+0x54), reloading vertex_constants (+0x10) and pixel_constants (+0x14) afresh
// on each step and storing each result (including null) without early exit.
// Preserves exact original write order: alphaValue writes [6] (+0x30) at step 5, while
// shadowMapPos writes [5] (+0x2c) at step 11.
void bind_shader_common_parameters(
    ConstantTable*& vertex_constants,
    ConstantTable*& pixel_constants,
    ParameterHandle (&common_handles)[kShaderCommonParameterCount],
    const ShaderCommonParameterHooks& hooks = {});

// Inlined wsShaderRearView (vtable 0x00a024b4, 0x5c bytes) constructed at slots 14 and 15
// in Decomp/native/shader_finalize.S (VA 0x530d76..0x530e58).
struct RearViewShader {
    ShaderBase base{};
    std::uint32_t vertex_shader = 0;           // +0x04
    std::uint32_t pixel_shader = 0;            // +0x08
    ConstantTable* vertex_constants = nullptr; // +0x10
    ParameterHandle common_handles[kShaderCommonParameterCount]{};
    ParameterHandle world_view_projection = nullptr; // +0x58 ("gMtxWorldViewProj")
};

// Inlined wsShaderCarLivery (vtable 0x00a0199c, 0x1ec bytes) constructed at slots
// 104, 106, 107, 108, and 105 in Decomp/native/shader_finalize.S (VA 0x53305d..0x53440d).
struct CarLiveryShader {
    ShaderBase base{};
    std::uint32_t vertex_shader = 0;           // +0x04
    std::uint32_t pixel_shader = 0;            // +0x08
    std::uint32_t field_0c = 0;                // +0x0c (mirrored in base.fields_0c_through_38[0])
    ConstantTable* vertex_constants = nullptr; // +0x10
    ConstantTable* pixel_constants = nullptr;  // +0x14
    ParameterHandle common_handles[kShaderCommonParameterCount]{}; // +0x18..+0x54
    std::uint32_t variant_58 = 0;              // +0x58 (2, 3, 4, 3, or 9)
    std::uint32_t field_5c = 0;                // +0x5c
    ParameterHandle world_view_projection = nullptr;     // +0x60 ("matWorldViewProj")
    ParameterHandle inverse_view = nullptr;              // +0x64 ("matInvView")
    ParameterHandle camera_position = nullptr;           // +0x68 ("vCameraPos")
    ParameterHandle world_matrix = nullptr;              // +0x6c ("matWorld")
    ParameterHandle world_inverse = nullptr;             // +0x70 ("matWorldInverse")
    ParameterHandle camera_pos = nullptr;                // +0x74 ("cameraPos")
    ParameterHandle light_dir = nullptr;                 // +0x78 ("lightDir")
    ParameterHandle model_space_light_dir = nullptr;     // +0x7c ("modelSpaceLightDir")
    ParameterHandle model_space_light_dir2 = nullptr;    // +0x80 ("modelSpaceLightDir2")
    ParameterHandle model_space_light_dir3 = nullptr;    // +0x84 ("modelSpaceLightDir3")
    ParameterHandle light_ambient = nullptr;             // +0x88 ("lightAmbient")
    ParameterHandle light_diffuse = nullptr;             // +0x8c ("lightDiffuse")
    ParameterHandle light_specular = nullptr;            // +0x90 ("lightSpecular")
    ParameterHandle car_world = nullptr;                 // +0x94 ("carWorld")
    ParameterHandle reflection_strength = nullptr;       // +0x98 ("g_reflectionStrength")
    ParameterHandle reflection_ambient = nullptr;        // +0x9c ("g_reflectionAmbient")
    ParameterHandle reflection_falloff = nullptr;        // +0xa0 ("g_reflectionFalloff")
    ParameterHandle dirt_color = nullptr;                // +0xa4 ("g_dirtColor")
    ParameterHandle dirt_scale = nullptr;                // +0xa8 ("g_dirtScale")
    ParameterHandle damage_scale = nullptr;              // +0xac ("g_damageScale")
    ParameterHandle mud_array = nullptr;                 // +0xb0 ("g_mudArray")
    ParameterHandle scratch_array = nullptr;             // +0xb4 ("g_scratchArray")
    ParameterHandle mud_scratch = nullptr;               // +0xb8 ("g_mudScratch")
    ParameterHandle tightness = nullptr;                 // +0xbc ("g_tightness")
    ParameterHandle tightness2 = nullptr;                // +0xc0 ("g_tightness2")
    ParameterHandle color0 = nullptr;                    // +0xc4 ("g_color0")
    ParameterHandle color1 = nullptr;                    // +0xc8 ("g_color1")
    ParameterHandle color2 = nullptr;                    // +0xcc ("g_color2")
    ParameterHandle noise_scale = nullptr;               // +0xd0 ("g_noiseScale")
    ParameterHandle dirt_slider = nullptr;               // +0xd4 ("g_dirtSlider")
    ParameterHandle reflection_grey_scale = nullptr;     // +0xd8 ("g_reflectionGreyScale")
    ParameterHandle mud_scratch_chrome_blend = nullptr;  // +0xdc ("mudScratchChromeBlend")
    ParameterHandle reflection_hdr = nullptr;            // +0xe0 ("g_reflectionHDR")
    ParameterHandle env_map_scroll = nullptr;            // +0xe4 ("g_envMapScroll")
    float transform[16]{};                               // +0xe8..+0x127 (4x4 identity)
    std::uint32_t tail_1c8[4]{};                         // +0x1c8..+0x1d4
    float tail_1d8 = 0.0f;                               // +0x1d8 (1.0f / 0x3f800000)
    std::uint32_t tail_1dc = 0;                          // +0x1dc
    std::uint32_t tail_1e0 = 0;                          // +0x1e0
    std::uint8_t flag_1e4 = 0;                           // +0x1e4
    std::uint32_t field_1e8 = 0;                         // +0x1e8
};

RearViewShader& init_rear_view_shader(RearViewShader& shader,
                                      std::uint32_t program_index,
                                      const ShaderCtorHooks& hooks = {});

CarLiveryShader& init_car_livery_shader(CarLiveryShader& shader,
                                        std::uint32_t program_index,
                                        std::uint32_t field_0c,
                                        std::uint32_t variant_58,
                                        const ShaderCtorHooks& hooks = {});

enum class ShaderFinalizeEntryKind : std::uint8_t {
    kDirectCtor = 0,
    kInlineRearView = 1,
    kInlineCarLivery = 2,
};

// Descriptor for one of the 256 ordered shader allocations & constructions in
// Decomp/native/shader_finalize.S (VA 0x530200..0x535631).
struct ShaderFinalizeDescriptor {
    ShaderFinalizeEntryKind kind = ShaderFinalizeEntryKind::kDirectCtor;
    std::uint16_t alloc_size = 0;              // bytes passed to operator new (IAT 0x92d4b4)
    std::uint16_t slot_index = 0;              // destination column in tables[0] (1..279)
    std::uint32_t ctor_va = 0;                 // callee VA for kDirectCtor (0 for inline kinds)
    std::uint8_t arg_count = 0;                // argument count (0..5; 1/3 params for inline)
    std::uint8_t prev_shader_arg_index = 0xffu; // arg receiving previous ECX shader ptr (0xff = none)
    std::uint32_t args[5]{};                   // left-to-right args (immediates / .rdata VAs)
    std::uint32_t xmm_rodata_va = 0;           // .rdata XMMWORD VA for 0x580ad0 (0 = none)
};

// Descriptor for one of the 54 individual pointer overrides in the tail of
// Decomp/native/shader_finalize.S (VA 0x53549f..0x53561e).
struct ShaderFinalizeOverride {
    std::uint8_t dst_table = 0;   // 2, 4, or 5
    std::uint16_t dst_column = 0; // destination column in tables[dst_table]
    std::uint16_t src_column = 0; // source column in tables[0]
};

struct ShaderFinalizeHooks {
    void* (*allocate_shader)(std::size_t size, void* user_data) = nullptr; // IAT 0x92d4b4
    ShaderBinding* (*construct_shader)(const ShaderFinalizeDescriptor& desc,
                                       void* storage,
                                       ShaderBinding* prev_shader,
                                       ShaderManager& manager,
                                       void* user_data) = nullptr;
    ShaderBinding* (*construct_inline_rear_view)(const ShaderFinalizeDescriptor& desc,
                                                 void* storage,
                                                 ShaderManager& manager,
                                                 void* user_data) = nullptr;
    ShaderBinding* (*construct_inline_car_livery)(const ShaderFinalizeDescriptor& desc,
                                                  void* storage,
                                                  ShaderManager& manager,
                                                  void* user_data) = nullptr;
    // Optional active-table slot representing manager +0xE18; initialized to
    // &manager.bindings.tables[0][0] at entry and reloaded before each of the 256 stores.
    ShaderBinding*** active_table_slot = nullptr;
    void* user_data = nullptr;
};

// Returns descriptor `call_index` (0..255) from Decomp/native/shader_finalize.S, or nullptr.
const ShaderFinalizeDescriptor* get_shader_finalize_descriptor(std::size_t call_index);

// Returns tail override `override_index` (0..53) from Decomp/native/shader_finalize.S, or nullptr.
const ShaderFinalizeOverride* get_shader_finalize_override(std::size_t override_index);

// Decomp/native/shader_finalize.S (VA 0x530200..0x535631):
// Sets active table pointer (+0xE18) to tables[0], executes all 256 ordered shader
// allocations and constructions (storing nullptr without invoking the constructor on
// null allocation), copies tables[0][0..10] into tables[1..5][0..10], fills
// tables[2][11..279] from tables[0][24], tables[4][11..279] from tables[0][20], and
// tables[5][11..279] from tables[0][31], and applies all 54 individual pointer overrides.
void finalize_shaders(ShaderManager& manager, const ShaderFinalizeHooks& hooks = {});

// ---------------------------------------------------------------------------
// Consolidated Shader Setup & Application Frame Loop (2)
// ---------------------------------------------------------------------------

inline constexpr std::size_t kShaderSetupCount = ShaderManager::kShaderRecordCount; // 225
inline constexpr std::size_t kFramePerfCounterCount = 11u;                          // 0xb
inline constexpr std::size_t kFrameStatsZeroCount = 7u;                             // +0xb60..+0xb78
inline constexpr float kFramePerfWindowResetMs = 2000.0f;                           // 0x44fa0000
inline constexpr std::int32_t kD3dErrDeviceLost = static_cast<std::int32_t>(0x88760868u);
inline constexpr std::int32_t kD3dErrDeviceNotReset = static_cast<std::int32_t>(0x88760869u);
inline constexpr std::uint32_t kFrameDeviceLostSleepMs = 50u;                       // 0x32
inline constexpr std::uint32_t kFrameClearTargetZ = 3u;
inline constexpr std::uint32_t kFrameClearTargetZStencil = 7u;
inline constexpr float kFrameMode3DefaultScale = 1.0f;                              // 0xa06558
inline constexpr float kFrameDoubleIntervalMultiplier = 2.0f;                       // 0xa06618
inline constexpr float kFrameSleepRemainingThresholdMs = 2.0f;                      // 0xa06618
inline constexpr std::uint32_t kFrameWaitInfinite = 0xffffffffu;

// Descriptor for one of the 225 create_shader_pair calls in Decomp/native/shader_setup.S
// (VA 0x52db30..0x52f4bb), preserving exact call order, slot index ((offset - 8) / 16),
// and original .rdata vertex/pixel shader bytecode addresses.
struct ShaderSetupDescriptor {
    std::uint32_t slot_index = 0;
    std::uint32_t vertex_bytecode_va = 0;
    std::uint32_t pixel_bytecode_va = 0;
};

struct ShaderSetupHooks {
    GraphicsDevice* device = nullptr;
    const void* (*resolve_bytecode)(std::uint32_t bytecode_va, void* user_data) = nullptr;
    bool (*create_pair_override)(ShaderRecord& record,
                                 std::uint32_t slot_index,
                                 std::uint32_t vertex_bytecode_va,
                                 std::uint32_t pixel_bytecode_va,
                                 void* user_data) = nullptr;
    ShaderPairCreateHooks pair_hooks{};
    void (*finalize_shaders)(ShaderManager& manager, void* user_data) = nullptr; // VA 0x530200
    ShaderFinalizeHooks finalize_hooks{};
    void (*release_manager_override)(ShaderManager& manager, void* user_data) = nullptr; // VA 0x52f4c0
    ShaderReleaseHooks release_hooks{};
    void* user_data = nullptr;
};

// Returns descriptor `call_index` (0..224) from the original 225-entry sequence in
// Decomp/native/shader_setup.S, or nullptr when out of range.
const ShaderSetupDescriptor* get_shader_setup_descriptor(std::size_t call_index);

// Decomp/native/shader_setup.S (VA 0x52db30..0x52f4bb): creates all 225 shader pairs in
// exact original order (continuing after failures), then calls finalize_shaders (0x530200)
// and returns true when all 225 succeeded, or calls release_shader_manager (0x52f4c0) and
// returns false if any creation failed.
bool setup_shaders(ShaderManager& manager, const ShaderSetupHooks& hooks = {});

// 16-byte rolling performance counter slot in wsGraphics (+0xab0..+0xb5f, 11 entries).
struct FramePerfCounter {
    std::uint32_t field_00 = 0;        // +0x00 (cleared each frame)
    std::uint32_t current_04 = 0;      // +0x04 (compared against peak_0c, then cleared)
    std::uint32_t latched_peak_08 = 0; // +0x08 (snapshot of peak_0c on 2000ms window rollover)
    std::uint32_t peak_0c = 0;         // +0x0c (running peak within current 2000ms window)
};

// Work-buffer view record adjusted before rendering in application_frame.S.
struct FrameViewRecord {
    float x_78 = 0.0f;           // +0x78
    float y_7c = 0.0f;           // +0x7c
    float right_80 = 0.0f;       // +0x80
    float bottom_84 = 0.0f;      // +0x84
    float width_88 = 0.0f;       // +0x88
    float height_8c = 0.0f;      // +0x8c
    float clip_5bc[4]{};         // +0x5bc..+0x5cb
    std::int32_t target_id_5d4 = 0; // +0x5d4
    std::uint32_t mode_5dc = 0;     // +0x5dc (0: viewport offset, 3: manager scale)
};

struct FrameRecord44Vector {
    Record44* begin = nullptr;        // +0x30
    Record44* end = nullptr;          // +0x34
    Record44* capacity_end = nullptr; // +0x38
};

// Active per-buffer frame work packet selected from wsGraphics +0x468[active_buffer_index_488].
struct FrameWorkBuffer {
    FrameViewRecord** view_records_begin_00 = nullptr; // +0x00
    FrameViewRecord** view_records_end_04 = nullptr;   // +0x04
    Record28Vector records28_24{};                     // +0x24..+0x2f
    FrameRecord44Vector records44_30{};                // +0x30..+0x3b
    std::uint32_t clear_colors_74[2]{};                // +0x74, +0x78
    std::uint32_t frame_ticks_80 = 0;                  // +0x80
    std::uint32_t post_flags_84 = 0;                   // +0x84
    std::uint8_t flag_90 = 0;                          // +0x90
    std::uint8_t skip_render_91 = 0;                   // +0x91
    std::uint8_t viewport_mode_92 = 0;                 // +0x92
    std::uint8_t flag_93 = 0;                          // +0x93
    std::uint8_t flag_98 = 0;                          // +0x98
    std::uint8_t flag_99 = 0;                          // +0x99
    std::uint8_t flag_9a = 0;                          // +0x9a
    std::uint8_t flag_1a4 = 0;                         // +0x1a4
};

struct FramePresentRect {
    std::int32_t left = 0;
    std::int32_t top = 0;
    std::int32_t right = 0;
    std::int32_t bottom = 0;
};

// External .rdata constants referenced by Decomp/native/application_frame.S whose
// exact original .rdata values are not independently recorded in the repository;
// parameterized explicitly rather than guessed.
struct ApplicationFrameRodata {
    float tick_scale_a0644c = 0.0f;         // unresolved .rdata float at 0x00a0644c
    float min_interval_scale_a06564 = 0.0f; // unresolved .rdata float at 0x00a06564
    double qpf_divisor_a06700 = 1000.0;     // unresolved .rdata double at 0x00a06700
};

// Portable representation of the wsGraphics fields read and written by
// Decomp/native/application_frame.S (VA 0x4a0af0..0x4a1861).
struct ApplicationFrameState {
    std::uint8_t flag_00 = 0;                                   // +0x00
    std::uint8_t use_custom_viewport_01 = 0;                    // +0x01
    std::uint8_t flag_02 = 0;                                   // +0x02
    DeviceViewport custom_viewport_1c{};                        // +0x1c..+0x33
    GraphicsDevice* device_78 = nullptr;                        // +0x78
    PresentParameters56 present_params_1b8{};                   // +0x1b8..+0x1ef
    std::uint8_t has_stencil_208 = 0;                           // +0x208
    std::uint32_t scratch_cursor_220 = 0;                       // +0x220
    std::uint32_t scratch_cursor_224 = 0;                       // +0x224
    std::uint32_t secondary_width_254 = 0;                      // +0x254
    std::uint32_t secondary_height_258 = 0;                     // +0x258
    ComResource* default_vdecl_298 = nullptr;                   // +0x298
    TextureResourceManagerState texture_manager_3a0{};          // +0x3a0
    ComResource* backbuffer_surface_41c = nullptr;              // +0x41c
    ComResource* colour_surfaces_428[2]{};                      // +0x428, +0x42c
    ComResource* depth_surface_430 = nullptr;                   // +0x430
    std::uint32_t colour_target_index_450 = 0;                  // +0x450
    std::uint8_t frame_done_454[2]{};                           // +0x454, +0x455
    void* frame_start_events_458[2]{};                          // +0x458, +0x45c
    void* frame_done_events_460[2]{};                           // +0x460, +0x464
    FrameWorkBuffer* work_buffers_468[2]{};                     // +0x468, +0x46c
    ComResource* queries_470[2][3]{};                           // +0x470..+0x487 (2 groups x 3)
    std::uint32_t active_buffer_index_488 = 0;                  // +0x488
    std::uint32_t requested_width_48c = 0;                      // +0x48c
    std::uint32_t requested_height_490 = 0;                     // +0x490
    std::uint32_t viewport_width_494 = 0;                       // +0x494
    std::uint32_t viewport_height_498 = 0;                      // +0x498
    std::int32_t viewport_x_49c = 0;                            // +0x49c
    std::int32_t viewport_y_4a0 = 0;                            // +0x4a0
    float frame_interval_ms_4b4 = 0.0f;                         // +0x4b4
    std::uint8_t viewport_mode_4b8 = 0;                         // +0x4b8
    std::uint8_t flag_4b9 = 0;                                  // +0x4b9
    std::uint32_t last_frame_qpc_lo_4c0 = 0;                    // +0x4c0
    std::uint32_t frame_counter_4c4 = 0;                        // +0x4c4
    std::uint32_t frame_ticks_4c8 = 0;                          // +0x4c8
    float elapsed_time_4cc = 0.0f;                              // +0x4cc
    std::uint32_t frame_steps_4d0[2]{};                         // +0x4d0, +0x4d4
    std::uint32_t last_frame_steps_4d8 = 0;                     // +0x4d8
    std::uint8_t flag_a5c = 0;                                  // +0xa5c
    std::uint8_t flag_a5d = 0;                                  // +0xa5d
    std::uint32_t cached_vdecl_a64 = 0;                         // +0xa64
    std::uint32_t cached_stream_vb_a68 = 0;                     // +0xa68
    std::uint32_t cached_stream_stride_a6c = 0;                 // +0xa6c
    std::uint32_t cached_indices_a70 = 0;                       // +0xa70
    std::uint8_t device_lost_a74 = 0;                           // +0xa74
    std::uint32_t field_a9c = 0;                                // +0xa9c
    std::uint32_t field_aa0 = 0;                                // +0xaa0
    std::uint32_t field_aa4 = 0;                                // +0xaa4
    std::uint32_t field_aa8 = 0;                                // +0xaa8
    FramePerfCounter perf_counters_ab0[kFramePerfCounterCount]{}; // +0xab0..+0xb5f
    std::uint32_t stats_b60[kFrameStatsZeroCount]{};            // +0xb60..+0xb78
    float perf_window_ms_b7c = 0.0f;                            // +0xb7c
    std::uint8_t flag_b80 = 0;                                  // +0xb80
    float fps_accum_ms_b84 = 0.0f;                              // +0xb84
    std::uint32_t fps_frame_count_b88 = 0;                      // +0xb88
    float fps_b8c = 0.0f;                                       // +0xb8c
    float last_frame_ms_b90 = 0.0f;                             // +0xb90
    float gpu_frame_ms_b94 = 0.0f;                              // +0xb94
    float cpu_pass_ms_b98 = 0.0f;                               // +0xb98
    std::uint8_t shutting_down_ba0 = 0;                         // +0xba0
    void* pending_request_ba4 = nullptr;                        // +0xba4
    std::uint8_t request_result_ba8 = 0;                        // +0xba8

    // External globals accessed by application_frame.S:
    WindowState* window_bfcc28 = nullptr;                       // [0x00bfcc28]
    GraphicsManagerState* manager_bfcd0c = nullptr;             // [0x00bfcd0c]
    std::uint32_t global_bfcc08 = 0;                            // [0x00bfcc08]
    double qpc_ticks_per_unit_c00b50 = 1.0;                     // [0x00c00b50]
};

struct ApplicationFrameHooks {
    // Win32 synchronization, window, and timer hooks
    void (*wait_for_single_object)(void* event_handle,
                                   std::uint32_t timeout_ms,
                                   void* user_data) = nullptr;           // IAT 0x92d124
    void (*set_event)(void* event_handle, void* user_data) = nullptr;    // IAT 0x92d120
    std::uint32_t (*get_foreground_window)(void* user_data) = nullptr;   // IAT 0x92d558
    void (*sleep_ms)(std::uint32_t ms, void* user_data) = nullptr;       // IAT 0x92d0d0
    void (*query_performance_counter)(std::int64_t* out_counter,
                                      void* user_data) = nullptr;        // IAT 0x92d0f4
    void (*query_performance_frequency)(std::int64_t* out_freq,
                                        void* user_data) = nullptr;      // IAT 0x92d0f0

    // D3D9 device and query hooks (set_render_target, set_depth_stencil_surface,
    // set_viewport, and present fall back to GraphicsDeviceVtable when unset)
    std::int32_t (*device_test_cooperative_level)(GraphicsDevice* device,
                                                  void* user_data) = nullptr; // vtable +0x0c
    std::int32_t (*device_reset)(GraphicsDevice* device,
                                 PresentParameters56* params,
                                 void* user_data) = nullptr;                  // vtable +0x40
    std::int32_t (*device_get_render_target)(GraphicsDevice* device,
                                             std::uint32_t index,
                                             ComResource** out_surface,
                                             void* user_data) = nullptr;      // vtable +0x98
    std::int32_t (*device_set_render_target)(GraphicsDevice* device,
                                             std::uint32_t index,
                                             ComResource* surface,
                                             void* user_data) = nullptr;      // vtable +0x94
    std::int32_t (*device_set_depth_stencil_surface)(GraphicsDevice* device,
                                                     ComResource* surface,
                                                     void* user_data) = nullptr; // vtable +0x9c
    std::int32_t (*device_clear)(GraphicsDevice* device,
                                 std::uint32_t count,
                                 const void* rects,
                                 std::uint32_t flags,
                                 std::uint32_t color,
                                 float z,
                                 std::uint32_t stencil,
                                 void* user_data) = nullptr;                  // vtable +0xac
    std::int32_t (*device_begin_scene)(GraphicsDevice* device,
                                       void* user_data) = nullptr;            // vtable +0xa4
    std::int32_t (*device_end_scene)(GraphicsDevice* device,
                                     void* user_data) = nullptr;              // vtable +0xa8
    std::int32_t (*device_set_viewport)(GraphicsDevice* device,
                                        const DeviceViewport* viewport,
                                        void* user_data) = nullptr;           // vtable +0xbc
    std::int32_t (*device_set_stream_source)(GraphicsDevice* device,
                                             std::uint32_t stream_number,
                                             ComResource* stream_data,
                                             std::uint32_t offset_in_bytes,
                                             std::uint32_t stride,
                                             void* user_data) = nullptr;      // vtable +0x190
    std::int32_t (*device_set_indices)(GraphicsDevice* device,
                                       ComResource* index_data,
                                       void* user_data) = nullptr;            // vtable +0x1a0
    std::int32_t (*device_set_vertex_declaration)(GraphicsDevice* device,
                                                  ComResource* decl,
                                                  void* user_data) = nullptr; // vtable +0x15c
    std::int32_t (*device_present)(GraphicsDevice* device,
                                   const FramePresentRect* source_rect,
                                   const FramePresentRect* dest_rect,
                                   std::uint32_t dest_window_override,
                                   const void* dirty_region,
                                   void* user_data) = nullptr;                // vtable +0x44
    std::int32_t (*query_issue)(ComResource* query,
                                std::uint32_t issue_flags,
                                void* user_data) = nullptr;                   // vtable +0x18
    std::int32_t (*query_get_data)(ComResource* query,
                                   std::uint64_t* out_data,
                                   std::uint32_t size,
                                   std::uint32_t flags,
                                   void* user_data) = nullptr;                // vtable +0x1c

    // wsGraphics internal callees
    std::uint8_t (*dispatch_request_4a1900)(ApplicationFrameState& state,
                                            void* request,
                                            void* user_data) = nullptr;       // VA 0x4a1900
    void (*set_viewport_size_4a22e0)(ApplicationFrameState& state,
                                     std::uint32_t width,
                                     std::uint32_t height,
                                     void* user_data) = nullptr;              // VA 0x4a22e0
    void (*release_device_4a6330)(ApplicationFrameState& state,
                                  void* user_data) = nullptr;                 // VA 0x4a6330
    bool (*restore_device_4a6560)(ApplicationFrameState& state,
                                  void* user_data) = nullptr;                 // VA 0x4a6560
    void (*flush_textures_override)(TextureResourceManagerState& manager,
                                    void* user_data) = nullptr;               // VA 0x542f80
    TextureResourceFlushHooks texture_flush_hooks{};
    void (*on_flag_9a_4adf00)(ApplicationFrameState& state,
                              std::uint32_t width,
                              std::uint32_t height,
                              void* user_data) = nullptr;                     // VA 0x4adf00
    void (*on_flag_1a4_4b0840)(ApplicationFrameState& state,
                               void* user_data) = nullptr;                    // VA 0x4b0840
    bool (*prepare_render_target_4a4f30)(ApplicationFrameState& state,
                                         void* user_data) = nullptr;          // VA 0x4a4f30
    void (*render_pass_stage1_4a7a50)(ApplicationFrameState& state,
                                      std::uint32_t pass,
                                      void* user_data) = nullptr;             // VA 0x4a7a50
    void (*render_pass_stage2_4a6760)(ApplicationFrameState& state,
                                      std::uint32_t pass,
                                      std::uint32_t flag,
                                      void* user_data) = nullptr;             // VA 0x4a6760
    std::uint32_t (*prepare_post_4b53c0)(void* user_data) = nullptr;          // VA 0x4b53c0 -> [out+0x10]
    void (*render_post_4abe30)(ApplicationFrameState& state,
                               std::uint32_t pass,
                               std::uint32_t post_flags,
                               std::uint32_t post_arg_a,
                               std::uint32_t post_arg_b,
                               void* user_data) = nullptr;                    // VA 0x4abe30
    void (*render_stage3_4ab9e0)(ApplicationFrameState& state,
                                 std::uint32_t pass,
                                 std::uint32_t flag,
                                 void* user_data) = nullptr;                  // VA 0x4ab9e0
    void (*render_stage4_4aaa50)(ApplicationFrameState& state,
                                 void* user_data) = nullptr;                  // VA 0x4aaa50
    void (*render_stage5_4aa2f0)(ApplicationFrameState& state,
                                 void* user_data) = nullptr;                  // VA 0x4aa2f0
    void (*finish_primary_pass_4a4fb0)(ApplicationFrameState& state,
                                       void* user_data) = nullptr;            // VA 0x4a4fb0

    ApplicationFrameRodata rodata{};
    void* user_data = nullptr;
};

// Decomp/native/application_frame.S (VA 0x4a0af0..0x4a1861): runs one wsGraphics render-thread
// frame handoff: shutdown guard, work-buffer event wait, pending-request dispatch (0x4a1900),
// skip-render bypass, viewport-mode update (0x4a22e0), 11-entry 2000ms perf-counter rollover,
// foreground-window and D3D9 cooperative-level / device-lost / Reset + restore (ignoring
// restore's AL result), texture flush (0x542f80), view-record offset/scale pass, GPU timestamp
// query issue/readout, 1- or 2-pass rendering with Record28/Record44 truncation on pass 1,
// cached D3D9 stream/index/vdecl reset, primary/secondary Present, frame-pacing spin/sleep loop
// with phase-drift QPC adjustment, rolling 1s FPS update, completion flag, index flip, and SetEvent.
void run_application_frame(ApplicationFrameState& state,
                           const ApplicationFrameHooks& hooks = {});

} // namespace rr::recovered::render
