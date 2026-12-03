#include "render.hpp"

namespace rr::recovered::render {
namespace {

inline void release_com(ComResource* resource) {
    if (resource != nullptr && resource->vtable != nullptr &&
        resource->vtable->release != nullptr) {
        resource->vtable->release(resource);
    }
}

// Fetch the next slot before clearing the previous slot so callbacks observe
// pre-clear state and any callback mutations to the next slot take effect.
inline ComResource* advance_com(ComResource*& previous, ComResource*& next) {
    ComResource* result = next;
    previous = nullptr;
    return result;
}

template <void (*ShaderBinding::*Method)(ShaderBinding*)>
void visit_shader_bindings_column_major(ShaderBindings& bindings) {
    for (std::size_t column = 0; column != ShaderBindings::kColumnCount; ++column) {
        for (std::size_t table = 0; table != ShaderBindings::kTableCount; ++table) {
            ShaderBinding* binding = bindings.tables[table][column];
            if (binding != nullptr && binding->*Method != nullptr) {
                (binding->*Method)(binding);
            }
        }
    }
    // Preserves live reads without clearing tables or deduplicating shared pointers.
}

void fill_identity_4x4(float (&matrix)[16]) {
    for (std::size_t i = 0; i != 16; ++i) {
        matrix[i] = (i % 5u == 0u) ? 1.0f : 0.0f;
    }
}

void init_base_with_hooks(ShaderBase& base,
                          ParameterHandle* common_handles,
                          const ShaderCtorHooks& hooks) {
    if (hooks.init_base != nullptr) {
        hooks.init_base(base, hooks.user_data);
        return;
    }
    init_shader_base(base);
    if (common_handles != nullptr) {
        // Indices owned by wsShader::ctor (+0x18..+0x38, +0x44, +0x50, +0x54).
        // Indices 9, 10, 12, 13 correspond to unowned +0x3c, +0x40, +0x48, +0x4c.
        for (std::size_t i = 0; i <= 8; ++i) {
            common_handles[i] = nullptr;
        }
        common_handles[11] = nullptr;
        common_handles[14] = nullptr;
        common_handles[15] = nullptr;
    }
}

ShaderProgramEntry resolve_indexed_program(std::uint32_t index,
                                           const ShaderCtorHooks& hooks) {
    if (hooks.resolve_program != nullptr) {
        return hooks.resolve_program(index, hooks.user_data);
    }
    if (hooks.programs != nullptr) {
        // Preserve original modulo-2^32 (index * 16) entry wrapping.
        const std::uint32_t wrapped_index = index & 0x0fffffffu;
        if (hooks.program_count == 0 || wrapped_index < hooks.program_count) {
            return hooks.programs[wrapped_index];
        }
    }
    return ShaderProgramEntry{};
}

ShaderProgramEntry resolve_fixed_program(std::uint32_t canonical_index,
                                         const ShaderCtorHooks& hooks) {
    if (hooks.fixed_program != nullptr) {
        return *hooks.fixed_program;
    }
    return resolve_indexed_program(canonical_index, hooks);
}

ParameterHandle lookup_via_table(ConstantTable* table,
                                 const char* name,
                                 const ShaderCtorHooks& hooks) {
    if (hooks.lookup_parameter != nullptr) {
        return hooks.lookup_parameter(table, name, hooks.user_data);
    }
    return lookup_shader_parameter(table, name);
}

ParameterHandle lookup_slot9_by_name(ConstantTable* table, const char* name) {
    if (table == nullptr || table->vtable == nullptr ||
        table->vtable->get_constant_by_name == nullptr) {
        return nullptr;
    }
    return table->vtable->get_constant_by_name(table, nullptr, name);
}

template <typename ShaderT>
struct ParamLookupSpec {
    bool is_pixel;
    const char* name;
    ParameterHandle ShaderT::* field;
};

template <typename ShaderT, std::size_t N>
void run_table_lookups(ShaderT& shader,
                       const ParamLookupSpec<ShaderT> (&specs)[N],
                       const ShaderCtorHooks& hooks) {
    for (const auto& spec : specs) {
        // Reload table pointer on each step: callbacks may mutate later tables.
        ConstantTable* table =
            spec.is_pixel ? shader.pixel_constants : shader.vertex_constants;
        shader.*(spec.field) = lookup_via_table(table, spec.name, hooks);
    }
}

template <typename ShaderT>
void notify_common_hook(ShaderT& shader,
                        ConstantTable* vertex_constants,
                        ConstantTable* pixel_constants,
                        ParameterHandle* common_handles,
                        const ShaderCtorHooks& hooks) {
    if (hooks.init_common != nullptr) {
        hooks.init_common(shader.base,
                          vertex_constants,
                          pixel_constants,
                          common_handles,
                          &shader,
                          hooks.user_data);
    }
}

void invoke_cleanup_pending(DevicePendingTargets& targets,
                            const PendingTargetsHooks& hooks) {
    if (hooks.cleanup != nullptr) {
        hooks.cleanup(targets, hooks.user_data);
    } else {
        cleanup_pending_targets(targets);
    }
}

bool strings_equal(const char* a, const char* b) {
    if (a == nullptr || b == nullptr) {
        return false;
    }
    while (*a == *b) {
        if (*a == '\0') {
            return true;
        }
        ++a;
        ++b;
    }
    return false;
}

} // namespace

// ---------------------------------------------------------------------------
// Existing Preserved APIs
// ---------------------------------------------------------------------------

void scale_matrix(Matrix3x4& matrix, float x, float y, float z) {
    for (unsigned i = 0; i != 3; ++i) matrix.values[i] *= x;
    for (unsigned i = 3; i != 6; ++i) matrix.values[i] *= y;
    for (unsigned i = 6; i != 9; ++i) matrix.values[i] *= z;
    // Translation values 9..11 are deliberately untouched.
}

ShaderBase& init_shader_base(ShaderBase& shader) {
    shader.vtable = kWsShaderVtable;
    for (auto& field : shader.fields_0c_through_38) field = 0;
    shader.field_44 = 0;
    shader.field_50 = 0;
    shader.field_54 = 0;
    return shader;
}

void destroy_shader_base(ShaderBase& shader) {
    shader.vtable = kWsShaderVtable;
}

void apply_shader_boolean_callback(ShaderBooleanState& state, const std::uint8_t* value) {
    if (value == nullptr) {
        return;
    }
    state.enabled = (*value != 0u) ? 1u : 0u;
}

std::uint32_t select_device_indexed_handle(const DeviceHandleTable& table) {
    if (table.use_primary != 0u) {
        return table.primary_handles[table.active_index];
    }
    return table.alternate_handles[table.active_index];
}

void cleanup_shader_bindings(ShaderBindings& bindings) {
    visit_shader_bindings_column_major<&ShaderBinding::release>(bindings);
}

// ---------------------------------------------------------------------------
// Consolidated Shader Routines (10)
// ---------------------------------------------------------------------------

ParameterHandle lookup_shader_parameter(ConstantTable* table, const char* name) {
    if (table == nullptr || table->vtable == nullptr ||
        table->vtable->get_description == nullptr ||
        table->vtable->get_constant == nullptr ||
        table->vtable->get_parameter_description == nullptr) {
        return nullptr;
    }
    ConstantTableDescription description{};
    // Only exact zero from get_description permits enumeration.
    if (table->vtable->get_description(table, &description) != 0) {
        return nullptr;
    }
    for (std::uint32_t index = 0; index < description.constants; ++index) {
        std::uint32_t count = 1u;
        ParameterHandle handle = table->vtable->get_constant(table, nullptr, index);
        if (handle == nullptr) {
            continue;
        }
        ParameterDescription parameter{};
        // Status and output count are deliberately ignored, matching original 0x542340.
        table->vtable->get_parameter_description(table, handle, &parameter, &count);
        if (strings_equal(parameter.name, name)) {
            return handle;
        }
    }
    return nullptr;
}

void release_shader_manager(ShaderManager& manager, const ShaderReleaseHooks& hooks) {
    if (hooks.cleanup_bindings != nullptr) {
        hooks.cleanup_bindings(manager.bindings, hooks.user_data);
    } else {
        cleanup_shader_bindings(manager.bindings);
    }

    for (std::size_t i = 0; i != ShaderManager::kCallbackCount; ++i) {
        ShaderCallback* object =
            (manager.callbacks != nullptr) ? manager.callbacks[i] : nullptr;
        if (object != nullptr && object->destroy != nullptr) {
            object->destroy(object, 1u);
        }
        // Reload manager.callbacks after the virtual call in case a callback replaced it.
        if (manager.callbacks != nullptr) {
            manager.callbacks[i] = nullptr;
        }
    }

    for (std::size_t i = 0; i != ShaderManager::kShaderRecordCount; ++i) {
        ShaderRecord& r = manager.shaders[i];
        ComResource* p = r.vertex_constants;
        release_com(p);
        p = advance_com(r.vertex_constants, r.vertex_shader);
        release_com(p);
        r.vertex_shader = nullptr;

        p = r.pixel_constants;
        release_com(p);
        p = advance_com(r.pixel_constants, r.pixel_shader);
        release_com(p);
        r.pixel_shader = nullptr;
    }
}

GlassShader& init_glass_shader(GlassShader& shader,
                               std::uint32_t index,
                               const char* shader_name,
                               std::uint32_t argument,
                               const ShaderCtorHooks& hooks) {
    init_base_with_hooks(shader.base, shader.common_handles, hooks);
    shader.base.vtable = kWsShaderGlassVtable;
    shader.name = shader_name;
    shader.reserved_5c = 0;
    shader.shader_index = index;
    shader.unknown_f0 = 0;
    shader.member_f4 = 0;
    shader.flag_f8 = 0;
    shader.argument = argument;
    shader.base.fields_0c_through_38[0] = argument;

    const ShaderProgramEntry entry = resolve_indexed_program(index, hooks);
    fill_identity_4x4(shader.transform);
    shader.vertex_shader = entry.vertex_shader;
    shader.pixel_shader = entry.pixel_shader;
    shader.base.unknown_04 = entry.vertex_shader;
    shader.base.unknown_08 = entry.pixel_shader;
    shader.vertex_constants = entry.vertex_constants;
    shader.pixel_constants = entry.pixel_constants;

    static constexpr ParamLookupSpec<GlassShader> kSpecs[] = {
        {false, "matWorldViewProj", &GlassShader::world_view_projection},
        {false, "matWorld", &GlassShader::world_matrix},
        {false, "matWorldInverse", &GlassShader::world_inverse},
        {false, "cameraPos", &GlassShader::camera_pos},
        {false, "matInvView", &GlassShader::inverse_view},
        {false, "lightDir", &GlassShader::light_dir},
        {true, "lightAmbient", &GlassShader::light_ambient},
        {true, "lightDiffuse", &GlassShader::light_diffuse},
        {true, "lightSpecular", &GlassShader::light_specular},
        {true, "s_reflectionStrength", &GlassShader::reflection_strength},
        {true, "s_glassColor", &GlassShader::glass_color},
        {true, "g_reflectionColor", &GlassShader::reflection_color},
        {true, "g_illuminateColor", &GlassShader::illuminate_color},
        {true, "s_cubeColor", &GlassShader::cube_color},
    };
    run_table_lookups(shader, kSpecs, hooks);
    notify_common_hook(shader,
                       shader.vertex_constants,
                       shader.pixel_constants,
                       shader.common_handles,
                       hooks);
    return shader;
}

NormalMappedShader& init_normal_mapped_shader(NormalMappedShader& shader,
                                              std::uint32_t index,
                                              const char* shader_name,
                                              std::uint32_t argument,
                                              const ShaderCtorHooks& hooks) {
    init_base_with_hooks(shader.base, shader.common_handles, hooks);
    shader.name = shader_name;
    shader.base.vtable = kWsShaderNormalMappedVtable;
    shader.argument = argument;
    shader.base.fields_0c_through_38[0] = argument;

    const ShaderProgramEntry entry = resolve_indexed_program(index, hooks);
    fill_identity_4x4(shader.transform);
    shader.vertex_shader = entry.vertex_shader;
    shader.pixel_shader = entry.pixel_shader;
    shader.base.unknown_04 = entry.vertex_shader;
    shader.base.unknown_08 = entry.pixel_shader;
    shader.vertex_constants = entry.vertex_constants;
    shader.pixel_constants = entry.pixel_constants;

    static constexpr ParamLookupSpec<NormalMappedShader> kSpecs[] = {
        {false, "matWorldViewProj", &NormalMappedShader::world_view_projection},
        {false, "matWorld", &NormalMappedShader::world_matrix},
        {false, "matWorldInverse", &NormalMappedShader::world_inverse},
        {false, "cameraPos", &NormalMappedShader::camera_pos},
        {false, "lightDir", &NormalMappedShader::light_dir},
        {false, "lightDir2", &NormalMappedShader::light_dir2},
        {false, "lightDir3", &NormalMappedShader::light_dir3},
        {true, "lightAmbient", &NormalMappedShader::light_ambient},
        {true, "lightDiffuse", &NormalMappedShader::light_diffuse},
        {true, "lightSpecular", &NormalMappedShader::light_specular},
        {false, "lightPoints", &NormalMappedShader::light_points},
        {true, "g_lightFalloffDistance", &NormalMappedShader::light_falloff_distance},
        {true, "g_attenuationFactor", &NormalMappedShader::attenuation_factor},
        {true, "g_dirtScale", &NormalMappedShader::dirt_scale},
        {true, "g_dirtColor", &NormalMappedShader::dirt_color},
        {true, "g_screenSpaceUVAdjust", &NormalMappedShader::screen_space_uv_adjust},
    };
    run_table_lookups(shader, kSpecs, hooks);
    shader.is_index_53 = (index == 0x53u) ? 1u : 0u;
    shader.is_index_5b = (index == 0x5bu) ? 1u : 0u;
    notify_common_hook(shader,
                       shader.vertex_constants,
                       shader.pixel_constants,
                       shader.common_handles,
                       hooks);
    return shader;
}

ShadowDrawShader& init_shadow_draw_shader(ShadowDrawShader& shader,
                                          std::uint32_t index,
                                          const ShaderCtorHooks& hooks) {
    init_base_with_hooks(shader.base, shader.common_handles, hooks);
    shader.base.vtable = kWsShaderShadowDrawVtable;
    shader.unknown_64 = 0;
    shader.unknown_68 = 0;
    shader.shader_index = index;

    const ShaderProgramEntry entry = resolve_indexed_program(index, hooks);
    shader.vertex_shader = entry.vertex_shader;
    shader.pixel_shader = entry.pixel_shader;
    shader.base.unknown_04 = entry.vertex_shader;
    shader.base.unknown_08 = entry.pixel_shader;
    shader.vertex_constants = entry.vertex_constants;
    shader.pixel_constants = entry.pixel_constants;

    static constexpr ParamLookupSpec<ShadowDrawShader> kSpecs[] = {
        {false, "matWorldViewProj", &ShadowDrawShader::world_view_projection},
        {false, "texelOffset", &ShadowDrawShader::vertex_texel_offset},
        {true, "texelOffset", &ShadowDrawShader::pixel_texel_offset},
    };
    run_table_lookups(shader, kSpecs, hooks);
    notify_common_hook(shader,
                       shader.vertex_constants,
                       shader.pixel_constants,
                       shader.common_handles,
                       hooks);
    return shader;
}

CarLightsShader& init_car_lights_shader(CarLightsShader& shader,
                                        std::uint32_t selected_variant,
                                        const ShaderCtorHooks& hooks) {
    init_base_with_hooks(shader.base, shader.common_parameters, hooks);
    shader.variant = selected_variant;
    shader.base.vtable = kWsShaderCarLightsVtable;

    const ShaderProgramEntry entry =
        resolve_fixed_program(kCarLightsProgramIndex, hooks);
    fill_identity_4x4(shader.transform);
    shader.vertex_program = entry.vertex_shader;
    shader.pixel_program = entry.pixel_shader;
    shader.base.unknown_04 = entry.vertex_shader;
    shader.base.unknown_08 = entry.pixel_shader;
    shader.vertex_parameters = entry.vertex_constants;
    shader.pixel_parameters = entry.pixel_constants;

    shader.world_view_projection =
        lookup_slot9_by_name(shader.vertex_parameters, "matWorldViewProj");
    shader.light_colour =
        lookup_slot9_by_name(shader.pixel_parameters, "lightColour");

    notify_common_hook(shader,
                       shader.vertex_parameters,
                       shader.pixel_parameters,
                       shader.common_parameters,
                       hooks);
    return shader;
}

CarGlassShader& init_car_glass_shader(CarGlassShader& shader,
                                      std::uint8_t first_flag,
                                      std::uint8_t second_flag,
                                      const ShaderCtorHooks& hooks) {
    init_base_with_hooks(shader.base, shader.common_parameters, hooks);
    shader.flag_58 = first_flag;
    shader.base.vtable = kWsShaderCarGlassVtable;
    shader.flag_59 = second_flag;
    shader.member_5c = 0;
    shader.unknown_b4 = 0;

    const ShaderProgramEntry entry =
        resolve_fixed_program(kCarGlassProgramIndex, hooks);
    fill_identity_4x4(shader.transform);
    shader.vertex_program = entry.vertex_shader;
    shader.pixel_program = entry.pixel_shader;
    shader.base.unknown_04 = entry.vertex_shader;
    shader.base.unknown_08 = entry.pixel_shader;
    shader.vertex_parameters = entry.vertex_constants;
    shader.pixel_parameters = entry.pixel_constants;

    shader.world_view_projection =
        lookup_slot9_by_name(shader.vertex_parameters, "matWorldViewProj");
    shader.inverse_view =
        lookup_slot9_by_name(shader.vertex_parameters, "matInvView");
    shader.camera_position =
        lookup_slot9_by_name(shader.vertex_parameters, "vCameraPos");
    shader.diffuse =
        lookup_slot9_by_name(shader.pixel_parameters, "diffuse");
    shader.reflectiveness =
        lookup_slot9_by_name(shader.pixel_parameters, "reflectiveness");

    notify_common_hook(shader,
                       shader.vertex_parameters,
                       shader.pixel_parameters,
                       shader.common_parameters,
                       hooks);
    return shader;
}

SeaShader& init_sea_shader(SeaShader& shader, const ShaderCtorHooks& hooks) {
    init_base_with_hooks(shader.base, shader.common_handles, hooks);
    shader.base.vtable = kWsShaderSeaVtable;
    shader.state_58 = 0;
    shader.state_80 = 0;
    shader.state_84 = 0;
    shader.flag_c8 = 0;
    fill_identity_4x4(shader.matrix);

    const ShaderProgramEntry entry = resolve_fixed_program(kSeaProgramIndex, hooks);
    shader.vertex_shader = entry.vertex_shader;
    shader.pixel_shader = entry.pixel_shader;
    shader.base.unknown_04 = entry.vertex_shader;
    shader.base.unknown_08 = entry.pixel_shader;
    shader.vertex_constants = entry.vertex_constants;
    shader.pixel_constants = entry.pixel_constants;

    // Reload table fields on every call; slots 9 & 11 are populated before
    // gWaveScale/gBumpSpeed and before hooks.init_common overwrites common_handles.
    shader.world_view_projection =
        lookup_slot9_by_name(shader.vertex_constants, "matWorldViewProj");
    shader.world = lookup_slot9_by_name(shader.vertex_constants, "matWorld");
    shader.eye_position =
        lookup_slot9_by_name(shader.pixel_constants, "eyePositionWS");
    shader.sun_angle = lookup_slot9_by_name(shader.pixel_constants, "g_sunAng");
    shader.timer = lookup_slot9_by_name(shader.vertex_constants, "gTimer");
    shader.bump_scale = lookup_slot9_by_name(shader.vertex_constants, "gBumpScale");
    shader.texture_scale =
        lookup_slot9_by_name(shader.vertex_constants, "gTextureScale");
    shader.common_handles[9] =
        lookup_slot9_by_name(shader.pixel_constants, "g_ambientColor");
    shader.common_handles[11] =
        lookup_slot9_by_name(shader.pixel_constants, "g_specularColor");
    shader.wave_scale = lookup_slot9_by_name(shader.vertex_constants, "gWaveScale");
    shader.bump_speed = lookup_slot9_by_name(shader.vertex_constants, "gBumpSpeed");

    notify_common_hook(shader,
                       shader.vertex_constants,
                       shader.pixel_constants,
                       shader.common_handles,
                       hooks);
    return shader;
}

void notify_shader_bindings_slot12(ShaderBindings& bindings) {
    visit_shader_bindings_column_major<&ShaderBinding::notify>(bindings);
}

void* select_shader_slot(const ShaderSlotTable& table, std::uint32_t index) {
    if (table.first_override != 0u) {
        return table.slots[ShaderSlotTable::kFirstOverrideIndex];
    }
    if (table.second_override != 0u) {
        return table.slots[ShaderSlotTable::kSecondOverrideIndex];
    }
    // Preserve 32-bit element stride scaling (index * 4 mod 2^32, including -1).
    const std::uint32_t scaled_bytes = index * 4u;
    const std::ptrdiff_t slot_offset =
        static_cast<std::ptrdiff_t>(static_cast<std::int32_t>(scaled_bytes)) / 4;
    return table.slots[slot_offset];
}

// ---------------------------------------------------------------------------
// Consolidated Device Routines (6)
// ---------------------------------------------------------------------------

void release_device_queries(DeviceResources& device) {
    for (std::size_t i = 0; i != DeviceResources::kQueryGroupCount; ++i) {
        ComResource** group = device.queries_470[i];
        ComResource* current = group[2];
        release_com(current);
        current = advance_com(group[2], group[1]);
        release_com(current);
        current = advance_com(group[1], group[0]);
        release_com(current);
        group[0] = nullptr;
    }
}

void destroy_device(DeviceResources& device, const DeviceDestroyHooks& hooks) {
    if (hooks.release_queries != nullptr) {
        hooks.release_queries(device, hooks.user_data);
    } else {
        release_device_queries(device);
    }

    ComResource* current = device.resource_290;
    release_com(current);
    current = advance_com(device.resource_290, device.resource_28c);
    release_com(current);
    current = advance_com(device.resource_28c, device.resource_204);
    release_com(current);
    device.resource_204 = nullptr;

    for (std::size_t i = 0; i != DeviceResources::kArray298Count; ++i) {
        release_com(device.resources_298[i]);
        device.resources_298[i] = nullptr;
    }

    current = device.resource_21c;
    release_com(current);
    current = advance_com(device.resource_21c, device.resource_218);
    release_com(current);
    current = advance_com(device.resource_218, device.resource_214);
    release_com(current);
    device.resource_214 = nullptr;

    for (auto& word : device.state_220) {
        word = 0u;
    }

    // Two pairs interleaved: +428,+420 then +42c,+424.
    for (std::size_t i = 0; i != 2; ++i) {
        current = device.resources_420[i + 2];
        release_com(current);
        current = advance_com(device.resources_420[i + 2], device.resources_420[i]);
        release_com(current);
        device.resources_420[i] = nullptr;
    }

    ComResource** const tail_chain[] = {
        &device.resource_430,
        &device.resource_438,
        &device.resource_434,
        &device.resource_440,
        &device.resource_43c,
        &device.resource_448,
        &device.resource_444,
        &device.resource_078,
        &device.resource_07c,
        &device.resource_070,
        &device.resource_074,
    };
    current = *tail_chain[0];
    release_com(current);
    for (std::size_t i = 0; i + 1 < sizeof(tail_chain) / sizeof(tail_chain[0]); ++i) {
        current = advance_com(*tail_chain[i], *tail_chain[i + 1]);
        release_com(current);
    }
    *tail_chain[sizeof(tail_chain) / sizeof(tail_chain[0]) - 1] = nullptr;
}

void reset_device_defaults(DeviceCachedState& state) {
    constexpr std::uint32_t kAllBits = 0xffffffffu;
    constexpr std::uint32_t kFloatOneBits = 0x3f800000u;
    constexpr std::uint32_t kFloat64Bits = 0x42800000u;

    struct DefaultWord {
        std::uint32_t offset;
        std::uint32_t value;
    };

    static constexpr DefaultWord kScalarDefaults[] = {
        {0x4f8u, 0u},           {0x4fcu, 3u},           {0x500u, 2u},
        {0x514u, 1u},           {0x518u, 0u},           {0x51cu, 1u},
        {0x528u, 2u},           {0x52cu, 1u},           {0x534u, 3u},
        {0x538u, 4u},           {0x53cu, 0u},           {0x540u, 8u},
        {0x544u, 0u},           {0x548u, 0u},           {0x54cu, 0u},
        {0x550u, 0u},           {0x564u, 0u},           {0x568u, 0u},
        {0x56cu, 0u},           {0x59cu, 0u},           {0x5acu, 0u},
        {0x5b0u, 1u},           {0x5b4u, 1u},           {0x5b8u, 1u},
        {0x5bcu, 8u},           {0x5c0u, 0u},           {0x5c4u, kAllBits},
        {0x5c8u, kAllBits},     {0x5ccu, kAllBits},     {0x570u, kFloatOneBits},
        {0x574u, kFloatOneBits},{0x6dcu, 0u},           {0x6e0u, 0u},
        {0x6e4u, 0u},           {0x6e8u, 0u},           {0x6ecu, 0u},
        {0x6f0u, 0u},           {0x6f4u, 0u},           {0x6f8u, 0u},
        {0x744u, kFloat64Bits}, {0x748u, kFloatOneBits},{0x754u, kFloatOneBits},
        {0x758u, 0u},           {0x75cu, 0u},           {0x774u, kFloat64Bits},
        {0x6fcu, 1u},           {0x700u, 1u},           {0x708u, 0u},
        {0x70cu, 0u},           {0x710u, 1u},           {0x714u, 1u},
        {0x718u, 0u},           {0x720u, 1u},           {0x724u, 2u},
        {0x728u, 0u},           {0x72cu, 0u},           {0x738u, 0u},
        {0x73cu, 0u},           {0x74cu, 0u},           {0x750u, 0u},
        {0x760u, 1u},           {0x764u, kAllBits},     {0x768u, 0u},
        {0x770u, 0u},           {0x778u, 0u},           {0x77cu, 15u},
        {0x784u, 0u},           {0x7a4u, kFloatOneBits},{0x7a8u, kFloatOneBits},
        {0x7acu, 0u},           {0x7b0u, 0u},           {0x7b4u, kFloatOneBits},
        {0x788u, 1u},           {0x78cu, 3u},           {0x790u, 1u},
        {0x794u, 0u},           {0x798u, 0u},           {0x79cu, 0u},
        {0x7bcu, 0u},           {0x7c0u, 0u},           {0x7c4u, 1u},
        {0x7c8u, 1u},           {0x7ccu, 1u},           {0x7d0u, 8u},
        {0x7d4u, 15u},          {0x7d8u, 15u},          {0x7dcu, 15u},
        {0x7e0u, kAllBits},     {0x7e4u, 0u},           {0x7f4u, 0u},
        {0x7f8u, 0u},           {0x7fcu, 0u},           {0x800u, 0u},
        {0x804u, 0u},           {0x7b8u, 0u},           {0x7e8u, 0u},
        {0x808u, 0u},           {0x80cu, 0u},           {0x810u, 0u},
        {0x814u, 0u},           {0x818u, 2u},           {0x81cu, 1u},
        {0x820u, 1u},
    };

    for (const auto& entry : kScalarDefaults) {
        state.words[entry.offset / 4u] = entry.value;
    }

    // Eight parallel 16-element arrays; gaps at +0x9a4 and +0xa2c..+0xa60 stay untouched.
    for (std::uint32_t i = 0; i != 16u; ++i) {
        const std::uint32_t slot = i;
        state.words[0x824u / 4u + slot] = 1u;
        state.words[0x864u / 4u + slot] = 1u;
        state.words[0x8a4u / 4u + slot] = 0u;
        state.words[0x8e4u / 4u + slot] = 1u;
        state.words[0x924u / 4u + slot] = 1u;
        state.words[0x964u / 4u + slot] = 1u;
        state.words[0x9acu / 4u + slot] = 0u;
        state.words[0x9ecu / 4u + slot] = 0u;
    }

    state.words[0xa68u / 4u] = 0u;
    state.words[0xa64u / 4u] = kAllBits;
    state.words[0xa6cu / 4u] = 0u;
    state.words[0xa70u / 4u] = 0u;
}

void clear_device_texture_cache(DeviceTextureCache& state, std::uint32_t unused) {
    (void)unused;
    for (std::uint32_t stage = 0; stage != DeviceTextureCache::kStageCount; ++stage) {
        if (state.texture_cache[stage] != 0u) {
            GraphicsDevice* current = state.device;
            if (current != nullptr && current->vtable != nullptr &&
                current->vtable->set_texture != nullptr) {
                current->vtable->set_texture(current, stage, nullptr);
            }
        }
        state.texture_cache[stage] = 0u;
    }
}

void cleanup_pending_targets(DevicePendingTargets& targets) {
    for (std::size_t idx = DevicePendingTargets::kResourceCount; idx-- != 0;) {
        if (targets.resources[idx] != nullptr) {
            release_com(targets.resources[idx]);
            targets.resources[idx] = nullptr;
        }
    }
    targets.viewport.x = 0u;
    targets.viewport.y = 0u;
    targets.viewport.width = 0u;
    targets.viewport.height = 0u;
    targets.viewport.min_depth = 0.0f;
    targets.viewport.max_depth = 0.0f;
}

bool prepare_pending_targets(DevicePendingTargets& targets,
                             const PendingTargetsHooks& hooks) {
    const std::uint32_t width =
        targets.requested_width < DevicePendingTargets::kMaxRequestedWidth
            ? targets.requested_width
            : DevicePendingTargets::kMaxRequestedWidth;
    const std::uint32_t height = (width * 9u) >> 4;

    if (targets.graphics == nullptr || targets.graphics->vtable == nullptr ||
        targets.graphics->vtable->create_texture == nullptr ||
        targets.graphics->vtable->create_depth_stencil_surface == nullptr ||
        targets.graphics->vtable->create_offscreen_plain_surface == nullptr) {
        invoke_cleanup_pending(targets, hooks);
        return false;
    }

    if (targets.graphics->vtable->create_texture(targets.graphics,
                                                 width,
                                                 height,
                                                 1u,
                                                 1u,
                                                 targets.color_format,
                                                 0u,
                                                 &targets.resources[0],
                                                 nullptr) < 0) {
        invoke_cleanup_pending(targets, hooks);
        return false;
    }
    if (targets.mode != 0u) {
        if (targets.graphics == nullptr || targets.graphics->vtable == nullptr ||
            targets.graphics->vtable->create_texture == nullptr ||
            targets.graphics->vtable->create_texture(targets.graphics,
                                                     width,
                                                     height,
                                                     1u,
                                                     1u,
                                                     targets.color_format,
                                                     0u,
                                                     &targets.resources[1],
                                                     nullptr) < 0) {
            invoke_cleanup_pending(targets, hooks);
            return false;
        }
    }
    if (targets.resources[0] == nullptr || targets.resources[0]->vtable == nullptr ||
        targets.resources[0]->vtable->get_surface_level == nullptr ||
        targets.resources[0]->vtable->get_surface_level(
            targets.resources[0], 0u, &targets.resources[2]) < 0) {
        invoke_cleanup_pending(targets, hooks);
        return false;
    }
    if (targets.mode != 0u) {
        if (targets.resources[1] == nullptr || targets.resources[1]->vtable == nullptr ||
            targets.resources[1]->vtable->get_surface_level == nullptr ||
            targets.resources[1]->vtable->get_surface_level(
                targets.resources[1], 0u, &targets.resources[3]) < 0) {
            invoke_cleanup_pending(targets, hooks);
            return false;
        }
    }
    if (targets.graphics == nullptr || targets.graphics->vtable == nullptr ||
        targets.graphics->vtable->create_depth_stencil_surface == nullptr ||
        targets.graphics->vtable->create_depth_stencil_surface(targets.graphics,
                                                               width,
                                                               height,
                                                               targets.depth_format,
                                                               0u,
                                                               0u,
                                                               1u,
                                                               &targets.resources[4],
                                                               nullptr) < 0) {
        invoke_cleanup_pending(targets, hooks);
        return false;
    }
    if (targets.graphics == nullptr || targets.graphics->vtable == nullptr ||
        targets.graphics->vtable->create_offscreen_plain_surface == nullptr ||
        targets.graphics->vtable->create_offscreen_plain_surface(targets.graphics,
                                                                 width,
                                                                 height,
                                                                 targets.color_format,
                                                                 2u,
                                                                 &targets.resources[5],
                                                                 nullptr) < 0) {
        invoke_cleanup_pending(targets, hooks);
        return false;
    }

    targets.viewport.x = 0u;
    targets.viewport.y = 0u;
    targets.viewport.width = width;
    targets.viewport.height = height;
    targets.viewport.min_depth = 0.0f;
    targets.viewport.max_depth = 1.0f;
    return true;
}

bool bind_pending_targets(DevicePendingTargets& targets,
                          const PendingTargetsHooks& hooks) {
    if (targets.pending == 0u) {
        return false;
    }
    targets.pending = 0u;

    const bool prepared = (hooks.prepare != nullptr)
                              ? hooks.prepare(targets, hooks.user_data)
                              : prepare_pending_targets(targets, hooks);
    if (!prepared) {
        return false;
    }

    ComResource* color =
        targets.resources[2u + (targets.mode != 0u ? targets.color_index : 0u)];
    if (targets.graphics == nullptr || targets.graphics->vtable == nullptr ||
        targets.graphics->vtable->set_render_target == nullptr ||
        targets.graphics->vtable->set_depth_stencil_surface == nullptr ||
        targets.graphics->vtable->set_viewport == nullptr) {
        invoke_cleanup_pending(targets, hooks);
        return false;
    }

    if (targets.graphics->vtable->set_render_target(targets.graphics, 0u, color) < 0) {
        invoke_cleanup_pending(targets, hooks);
        return false;
    }
    if (targets.graphics == nullptr || targets.graphics->vtable == nullptr ||
        targets.graphics->vtable->set_depth_stencil_surface == nullptr ||
        targets.graphics->vtable->set_depth_stencil_surface(
            targets.graphics, targets.resources[4]) < 0) {
        invoke_cleanup_pending(targets, hooks);
        return false;
    }
    if (targets.graphics == nullptr || targets.graphics->vtable == nullptr ||
        targets.graphics->vtable->set_viewport == nullptr ||
        targets.graphics->vtable->set_viewport(targets.graphics, &targets.viewport) < 0) {
        invoke_cleanup_pending(targets, hooks);
        return false;
    }

    targets.bound_mode = targets.mode;
    targets.bound = 1u;
    return true;
}

} // namespace rr::recovered::render
