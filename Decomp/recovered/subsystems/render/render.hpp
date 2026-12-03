#pragma once
// Integrated Tier-3 behavioral recovery for Riff Racer render/shader/device helpers.
// Tier-3 classification: high_level_unmatched (0 compiler-built matching-byte credit).
//
// Portable C++17 representation derived from Decomp/recovered/render_helpers.{hpp,cpp},
// Decomp/native/{shader_base_destructor,shader_boolean_callback,device_indexed_handle_select}.S,
// and consolidated oracle-verified batches:
//   Shader: source-56, source-60, source-200, source-203, source-249, source-251,
//           source-252, source-253, source-383, source-570
//   Device: source-197, source-218, source-458, source-586, source-588, source-589
#include "../common/types.hpp"
#include <cstddef>
#include <cstdint>

namespace rr::recovered::render {

inline constexpr std::uint32_t kWsShaderVtable = 0x009fe7e0u;
inline constexpr std::uint32_t kWsShaderShadowDrawVtable = 0x00a013d8u;
inline constexpr std::uint32_t kWsShaderCarLightsVtable = 0x00a0145cu;
inline constexpr std::uint32_t kWsShaderSeaVtable = 0x00a015d0u;
inline constexpr std::uint32_t kWsShaderCarGlassVtable = 0x00a016d8u;
inline constexpr std::uint32_t kWsShaderNormalMappedVtable = 0x00a01808u;
inline constexpr std::uint32_t kWsShaderGlassVtable = 0x00a01940u;

inline constexpr std::uint32_t kCarGlassProgramIndex = 141u;
inline constexpr std::uint32_t kCarLightsProgramIndex = 142u;
inline constexpr std::uint32_t kSeaProgramIndex = 145u;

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

struct ComResource;

struct ComResourceVtable {
    std::uint32_t (*release)(ComResource* self) = nullptr;
    std::int32_t (*get_surface_level)(ComResource* self,
                                      std::uint32_t level,
                                      ComResource** out_surface) = nullptr;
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
// Consolidated Device Routines (6)
// ---------------------------------------------------------------------------

// Dependency helper from source-197 (VA 0x4a4d20).
void release_device_queries(DeviceResources& device);

// source-197: device-destroy (VA 0x4a5c40..0x4a5e76).
void destroy_device(DeviceResources& device, const DeviceDestroyHooks& hooks = {});

// source-218: device-defaults (VA 0x4a5e80..0x4a632a).
void reset_device_defaults(DeviceCachedState& state);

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

} // namespace rr::recovered::render
