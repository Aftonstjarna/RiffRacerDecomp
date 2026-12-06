#include "render.hpp"

#include <cstdlib>
#include <cstring>
#include <new>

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
// Consolidated Native Shader Registration and Derived Constructors (10)
// ---------------------------------------------------------------------------

void register_shader_boolean_callback(ShaderBooleanCallbackDescriptor& descriptor,
                                      ShaderBooleanCallbackFn callback,
                                      const ShaderBooleanRegisterHooks& hooks) {
    if (callback == nullptr) {
        return;
    }
    if ((descriptor.flags & 1u) != 0u && hooks.remove_slot != nullptr) {
        hooks.remove_slot(&descriptor, hooks.user_data);
    }
    descriptor.self_descriptor = &descriptor;
    descriptor.callback = callback;
    if (hooks.register_slot != nullptr) {
        hooks.register_slot(&descriptor, kShaderBooleanCallbackSlot, hooks.user_data);
    }
}

Basic2dShader& init_basic2d_shader(Basic2dShader& shader,
                                   std::uint32_t index,
                                   const ShaderCtorHooks& hooks) {
    init_base_with_hooks(shader.base, shader.common_handles, hooks);
    const ShaderProgramEntry entry = resolve_indexed_program(index, hooks);
    shader.base.vtable = kWsShaderBasic2dVtable;
    shader.vertex_shader = entry.vertex_shader;
    shader.pixel_shader = entry.pixel_shader;
    shader.base.unknown_04 = entry.vertex_shader;
    shader.base.unknown_08 = entry.pixel_shader;
    shader.vertex_constants = entry.vertex_constants;
    shader.pixel_constants = entry.pixel_constants;

    shader.world_view_projection =
        lookup_slot9_by_name(shader.vertex_constants, "matWorldViewProj");
    shader.texture_matrix =
        lookup_slot9_by_name(shader.vertex_constants, "gMtxTexture");

    static constexpr ParamLookupSpec<Basic2dShader> kSpecs[] = {
        {true, "g_paletteV", &Basic2dShader::palette_v},
        {true, "lightDiffuse", &Basic2dShader::light_diffuse},
        {true, "lightSpecular", &Basic2dShader::light_specular},
        {true, "lightAmbient", &Basic2dShader::light_ambient},
        {false, "lightPoints", &Basic2dShader::vertex_light_points},
        {true, "lightPoints", &Basic2dShader::pixel_light_points},
        {true, "g_lightFalloffDistance", &Basic2dShader::light_falloff_distance},
        {true, "g_attenuationFactor", &Basic2dShader::attenuation_factor},
        {false, "cameraPos", &Basic2dShader::camera_pos},
        {false, "matWorld", &Basic2dShader::world_matrix},
        {false, "matWorldInverse", &Basic2dShader::world_inverse},
        {false, "g_fakeWall", &Basic2dShader::fake_wall},
        {false, "g_fakeFloor", &Basic2dShader::fake_floor},
        {true, "g_screenSize", &Basic2dShader::screen_size},
    };
    run_table_lookups(shader, kSpecs, hooks);

    std::memset(shader.matrix_98, 0, sizeof(shader.matrix_98));
    std::memset(shader.matrix_d8, 0, sizeof(shader.matrix_d8));
    std::memset(shader.matrix_118, 0, sizeof(shader.matrix_118));
    shader.is_index_3 = (index == 3u) ? 1u : 0u;
    return shader;
}

DriftShader& init_drift_shader(DriftShader& shader, const ShaderCtorHooks& hooks) {
    init_basic2d_shader(shader.basic2d, kDriftProgramIndex, hooks);
    shader.basic2d.base.vtable = kWsShaderDriftVtable;
    shader.vertex_drift_icon_params =
        lookup_slot9_by_name(shader.basic2d.vertex_constants, "driftIconParams");
    shader.pixel_drift_icon_params =
        lookup_slot9_by_name(shader.basic2d.pixel_constants, "driftIconParams");
    std::memset(shader.icon_matrix_164, 0, sizeof(shader.icon_matrix_164));
    return shader;
}

DrawPrimShader& init_draw_prim_shader(DrawPrimShader& shader,
                                      std::uint32_t index,
                                      const ShaderCtorHooks& hooks) {
    init_base_with_hooks(shader.base, shader.common_handles, hooks);
    const ShaderProgramEntry entry = resolve_indexed_program(index, hooks);
    shader.base.vtable = kWsShaderDrawPrimVtable;
    shader.vertex_shader = entry.vertex_shader;
    shader.pixel_shader = entry.pixel_shader;
    shader.base.unknown_04 = entry.vertex_shader;
    shader.base.unknown_08 = entry.pixel_shader;
    shader.vertex_constants = entry.vertex_constants;
    shader.pixel_constants = entry.pixel_constants;

    static constexpr ParamLookupSpec<DrawPrimShader> kSpecs[] = {
        {false, "matWorldViewProj", &DrawPrimShader::world_view_projection},
        {false, "gMtxTexture", &DrawPrimShader::texture_matrix},
        {false, "matWorld", &DrawPrimShader::world_matrix},
        {true, "matInvProj", &DrawPrimShader::inv_proj},
        {true, "matInvViewProj", &DrawPrimShader::inv_view_proj},
        {true, "g_softness", &DrawPrimShader::softness},
        {true, "g_distortionScale", &DrawPrimShader::distortion_scale},
        {true, "datLightPos", &DrawPrimShader::light_pos},
        {true, "datLightCol", &DrawPrimShader::light_col},
    };
    run_table_lookups(shader, kSpecs, hooks);

    // Written before the final eyeDir lookup in original VA 0x5676a6..0x5676c1.
    shader.is_index_11 = (index == 0x11u) ? 1u : 0u;
    shader.eye_dir = lookup_via_table(shader.pixel_constants, "eyeDir", hooks);

    notify_common_hook(shader,
                       shader.vertex_constants,
                       shader.pixel_constants,
                       shader.common_handles,
                       hooks);
    return shader;
}

DepthWriteShader& init_depth_write_shader(DepthWriteShader& shader,
                                          std::uint32_t index,
                                          std::uint32_t argument_5c,
                                          const ShaderCtorHooks& hooks) {
    init_base_with_hooks(shader.base, shader.common_handles, hooks);
    shader.shader_index = index;
    shader.base.vtable = kWsShaderDepthWriteVtable;
    shader.argument_5c = argument_5c;

    const ShaderProgramEntry entry = resolve_indexed_program(index, hooks);
    shader.vertex_shader = entry.vertex_shader;
    shader.pixel_shader = entry.pixel_shader;
    shader.base.unknown_04 = entry.vertex_shader;
    shader.base.unknown_08 = entry.pixel_shader;
    shader.vertex_constants = entry.vertex_constants;
    shader.pixel_constants = entry.pixel_constants;

    static constexpr ParamLookupSpec<DepthWriteShader> kSpecs[] = {
        {false, "matWorldViewProj", &DepthWriteShader::world_view_projection},
        {false, "matWorld", &DepthWriteShader::world_matrix},
        {false, "matWorldRot", &DepthWriteShader::world_rot},
    };
    run_table_lookups(shader, kSpecs, hooks);

    fill_identity_4x4(shader.transform);
    notify_common_hook(shader,
                       shader.vertex_constants,
                       shader.pixel_constants,
                       shader.common_handles,
                       hooks);
    return shader;
}

FxaaShader& init_fxaa_shader(FxaaShader& shader,
                             std::uint32_t viewport_width,
                             std::uint32_t viewport_height,
                             const ShaderCtorHooks& hooks) {
    init_base_with_hooks(shader.base, shader.common_handles, hooks);
    shader.base.vtable = kWsShaderFxaaVtable;

    const ShaderProgramEntry entry =
        resolve_fixed_program(kFxaaProgramIndex, hooks);

    // Vertex pointers are installed and queried before pixel pointers in VA 0x57953e..0x5795a0.
    shader.vertex_shader = entry.vertex_shader;
    shader.base.unknown_04 = entry.vertex_shader;
    shader.vertex_constants = entry.vertex_constants;
    shader.world_view_projection =
        lookup_slot9_by_name(shader.vertex_constants, "matWorldViewProj");
    shader.vertex_buffer_info =
        lookup_slot9_by_name(shader.vertex_constants, "gBufferInfo");

    shader.pixel_shader = entry.pixel_shader;
    shader.base.unknown_08 = entry.pixel_shader;
    shader.pixel_constants = entry.pixel_constants;
    shader.pixel_buffer_info =
        lookup_slot9_by_name(shader.pixel_constants, "gBufferInfo");
    shader.final_tone =
        lookup_slot9_by_name(shader.pixel_constants, "g_finalTone");

    // Preserve exact unsigned-32 -> IEEE-754 binary64 -> binary32 rounding (0xa071b0)
    // and 0.5f (0xa06508) / 1.0f (0xa06558) divisions.
    const float width_f = static_cast<float>(static_cast<double>(viewport_width));
    const float height_f = static_cast<float>(static_cast<double>(viewport_height));
    shader.width = width_f;
    shader.height = height_f;
    shader.reserved_80 = 0;
    shader.reserved_84 = 0;
    shader.half_texel_x = 0.5f / width_f;
    shader.half_texel_y = 0.5f / height_f;
    shader.inv_width = 1.0f / width_f;
    shader.inv_height = 1.0f / height_f;
    return shader;
}

DecalShader& init_decal_shader(DecalShader& shader, const ShaderCtorHooks& hooks) {
    init_base_with_hooks(shader.base, shader.common_handles, hooks);
    shader.base.vtable = kWsShaderDecalVtable;

    const ShaderProgramEntry entry =
        resolve_fixed_program(kDecalProgramIndex, hooks);
    shader.vertex_shader = entry.vertex_shader;
    shader.pixel_shader = entry.pixel_shader;
    shader.base.unknown_04 = entry.vertex_shader;
    shader.base.unknown_08 = entry.pixel_shader;
    shader.vertex_constants = entry.vertex_constants;
    shader.pixel_constants = entry.pixel_constants;

    shader.world_view_projection =
        lookup_slot9_by_name(shader.vertex_constants, "matWorldViewProj");

    notify_common_hook(shader,
                       shader.vertex_constants,
                       shader.pixel_constants,
                       shader.common_handles,
                       hooks);
    return shader;
}

CarPaintShader& init_car_paint_shader(CarPaintShader& shader,
                                      std::uint32_t argument_58,
                                      const ShaderCtorHooks& hooks) {
    init_base_with_hooks(shader.base, shader.common_handles, hooks);
    shader.base.vtable = kWsShaderCarPaintVtable;
    shader.argument_58 = argument_58;
    shader.member_5c = 0;
    shader.member_b0 = 0;
    shader.member_b4 = 0;
    fill_identity_4x4(shader.transform);

    const ShaderProgramEntry entry =
        resolve_fixed_program(kCarPaintProgramIndex, hooks);
    shader.vertex_shader = entry.vertex_shader;
    shader.pixel_shader = entry.pixel_shader;
    shader.base.unknown_04 = entry.vertex_shader;
    shader.base.unknown_08 = entry.pixel_shader;
    shader.vertex_constants = entry.vertex_constants;
    shader.pixel_constants = entry.pixel_constants;

    static constexpr ParamLookupSpec<CarPaintShader> kSpecs[] = {
        {false, "matWorldViewProj", &CarPaintShader::world_view_projection},
        {false, "matInvView", &CarPaintShader::inverse_view},
        {false, "vCameraPos", &CarPaintShader::camera_position},
        {false, "mudScratchChromeBlend", &CarPaintShader::mud_scratch_chrome_blend},
    };
    run_table_lookups(shader, kSpecs, hooks);

    notify_common_hook(shader,
                       shader.vertex_constants,
                       shader.pixel_constants,
                       shader.common_handles,
                       hooks);
    return shader;
}

ShadowGenShader& init_shadow_gen_shader(ShadowGenShader& shader,
                                        std::uint32_t index,
                                        const ShaderCtorHooks& hooks) {
    init_base_with_hooks(shader.base, shader.common_handles, hooks);
    shader.shader_index = index;
    shader.base.vtable = kWsShaderShadowGenVtable;
    fill_identity_4x4(shader.transform);

    const ShaderProgramEntry entry = resolve_indexed_program(index, hooks);
    shader.vertex_shader = entry.vertex_shader;
    shader.pixel_shader = entry.pixel_shader;
    shader.base.unknown_04 = entry.vertex_shader;
    shader.base.unknown_08 = entry.pixel_shader;
    shader.vertex_constants = entry.vertex_constants;
    shader.pixel_constants = entry.pixel_constants;

    static constexpr ParamLookupSpec<ShadowGenShader> kSpecs[] = {
        {false, "matWorldViewProj", &ShadowGenShader::world_view_projection},
        {false, "skinMatrixArray", &ShadowGenShader::skin_matrix_array},
    };
    run_table_lookups(shader, kSpecs, hooks);

    notify_common_hook(shader,
                       shader.vertex_constants,
                       shader.pixel_constants,
                       shader.common_handles,
                       hooks);
    return shader;
}

DebugShader& init_debug_shader(DebugShader& shader,
                               std::uint32_t index,
                               const float (&colour)[4],
                               const ShaderCtorHooks& hooks) {
    init_base_with_hooks(shader.base, shader.common_handles, hooks);
    shader.base.vtable = kWsShaderDebugVtable;
    std::memcpy(shader.colour, colour, sizeof(shader.colour));
    fill_identity_4x4(shader.transform);

    const ShaderProgramEntry entry = resolve_indexed_program(index, hooks);
    shader.vertex_shader = entry.vertex_shader;
    shader.pixel_shader = entry.pixel_shader;
    shader.base.unknown_04 = entry.vertex_shader;
    shader.base.unknown_08 = entry.pixel_shader;
    shader.vertex_constants = entry.vertex_constants;
    shader.pixel_constants = entry.pixel_constants;

    static constexpr ParamLookupSpec<DebugShader> kSpecs[] = {
        {false, "matWorldViewProj", &DebugShader::world_view_projection},
        {true, "diffuse", &DebugShader::diffuse},
        {true, "g_vTextureDims", &DebugShader::texture_dims},
    };
    run_table_lookups(shader, kSpecs, hooks);
    return shader;
}

// ---------------------------------------------------------------------------
// Consolidated Device, Query, Window, Buffer, and GraphicsEntry Routines
// ---------------------------------------------------------------------------

namespace {

void invoke_release_device_queries(DeviceQueryState& state,
                                   const DeviceQueryHooks& hooks) {
    if (hooks.release_queries != nullptr) {
        hooks.release_queries(state, hooks.user_data);
    } else {
        release_query_slots(state.queries);
    }
}

void invoke_set_viewport_size(PresentationState& state,
                              std::uint32_t width,
                              std::uint32_t height,
                              const PresentationHooks& hooks) {
    if (hooks.set_viewport_size != nullptr) {
        hooks.set_viewport_size(state, width, height, hooks.user_data);
    } else {
        state.requested_width = width;
        state.requested_height = height;
    }
}

void assign_caps_range(DeviceCapsState& state,
                       const char* text,
                       std::uint32_t count,
                       const MinimumCapsHooks& hooks) {
    if (hooks.assign_range != nullptr) {
        hooks.assign_range(state, text, count, hooks.user_data);
    } else {
        state.diagnostic.assign(text, count);
    }
}

void append_caps_range(DeviceCapsState& state,
                       const char* text,
                       std::uint32_t count,
                       const MinimumCapsHooks& hooks) {
    if (hooks.append_range != nullptr) {
        hooks.append_range(state, text, count, hooks.user_data);
    } else {
        state.diagnostic.append(text, count);
    }
}

void assign_caps_terminated(DeviceCapsState& state,
                            const char* text,
                            const MinimumCapsHooks& hooks) {
    if (hooks.assign_terminated != nullptr) {
        hooks.assign_terminated(state, text, hooks.user_data);
    } else {
        state.diagnostic.assign(text);
    }
}

void append_caps_terminated(DeviceCapsState& state,
                            const char* text,
                            const MinimumCapsHooks& hooks) {
    if (hooks.append_terminated != nullptr) {
        hooks.append_terminated(state, text, hooks.user_data);
    } else {
        state.diagnostic.append(text);
    }
}

GraphicsReferenceBase* graphics_reference_base(GraphicsResourcePrefix* resource) {
    auto* vbptr_addr = reinterpret_cast<char*>(&resource->virtual_base_offsets);
    return reinterpret_cast<GraphicsReferenceBase*>(
        vbptr_addr + resource->virtual_base_offsets[1]);
}

void decrement_graphics_reference(GraphicsResourcePrefix* resource) {
    GraphicsReferenceBase* base = graphics_reference_base(resource);
    // Unsigned subtraction deliberately preserves the original zero underflow.
    if (--base->references == 0u) {
        if (base->vtable != nullptr && base->vtable->destroy != nullptr) {
            base->vtable->destroy(base, 1u);
        }
    }
}

std::uint32_t graphics_entry_count(const GraphicsEntryTable& table) {
    const std::ptrdiff_t diff_bytes =
        reinterpret_cast<const char*>(table.end) -
        reinterpret_cast<const char*>(table.begin);
    const std::ptrdiff_t count =
        diff_bytes / static_cast<std::ptrdiff_t>(sizeof(GraphicsEntry));
    return static_cast<std::uint32_t>(count);
}

} // namespace

void release_query_slots(
    ComResource* (&queries)[DeviceResources::kQueryGroupCount]
                           [DeviceResources::kQueryGroupSize]) {
    for (std::size_t i = 0; i != DeviceResources::kQueryGroupCount; ++i) {
        ComResource** group = queries[i];
        ComResource* current = group[2];
        release_com(current);
        current = advance_com(group[2], group[1]);
        release_com(current);
        current = advance_com(group[1], group[0]);
        release_com(current);
        group[0] = nullptr;
    }
}

void release_device_queries(DeviceResources& device) {
    release_query_slots(device.queries_470);
}

void create_device_queries(DeviceQueryState& state, const DeviceQueryHooks& hooks) {
    for (std::size_t group = 0; group != DeviceResources::kQueryGroupCount; ++group) {
        ComResource** slots = state.queries[group];
        // Reload state.device before every call: callbacks can replace it.
        if (state.device == nullptr || state.device->vtable == nullptr ||
            state.device->vtable->create_query == nullptr ||
            state.device->vtable->create_query(state.device, kQueryTypeEvent, &slots[0]) < 0) {
            invoke_release_device_queries(state, hooks);
            return;
        }
        if (state.device == nullptr || state.device->vtable == nullptr ||
            state.device->vtable->create_query == nullptr ||
            state.device->vtable->create_query(state.device, kQueryTypeEvent, &slots[1]) < 0 ||
            state.device == nullptr || state.device->vtable == nullptr ||
            state.device->vtable->create_query == nullptr ||
            state.device->vtable->create_query(
                state.device, kQueryTypeTimestampDisjoint, &slots[2]) < 0) {
            invoke_release_device_queries(state, hooks);
            return;
        }
    }
}

void update_presentation_parameters(PresentationState& state,
                                    const PresentationHooks& hooks) {
    const DisplayMode* modes = state.modes;
    const std::uint32_t count = state.mode_count;
    if (state.fullscreen != 0u) {
        std::uint32_t upper_w = 0xffffffffu;
        std::uint32_t upper_h = 0xffffffffu;
        std::uint32_t lower_w = 0u;
        std::uint32_t lower_h = 0u;
        bool exact = false;
        for (std::uint32_t i = 0; i < count; ++i) {
            const std::uint32_t w = modes[i].width;
            const std::uint32_t h = modes[i].height;
            if (w == state.requested_width && h == state.requested_height) {
                exact = true;
                break;
            }
            if (w >= state.requested_width && h >= state.requested_height) {
                if (w <= upper_w && h <= upper_h) {
                    upper_w = w;
                    upper_h = h;
                }
            } else if (w >= lower_w && h >= lower_h) {
                lower_w = w;
                lower_h = h;
            }
        }
        if (!exact) {
            const bool has_upper = (upper_w != 0xffffffffu);
            state.requested_width = has_upper ? upper_w : lower_w;
            state.requested_height = has_upper ? upper_h : lower_h;
        }
        invoke_set_viewport_size(state, state.requested_width, state.requested_height, hooks);
    } else {
        std::uint32_t max_w = 0u;
        std::uint32_t max_h = 0u;
        for (std::uint32_t i = 0; i < count; ++i) {
            if (modes[i].width >= max_w) {
                max_w = modes[i].width;
                if (modes[i].height >= max_h) {
                    max_h = modes[i].height;
                }
            }
        }
        if (state.requested_width > max_w || state.requested_height > max_h) {
            invoke_set_viewport_size(state, max_w, max_h, hooks);
        }
    }

    state.param_24c = state.source_274;
    state.param_1c8 = state.source_200;
    const std::uint32_t w = state.requested_width;
    const std::uint32_t h = state.requested_height;
    state.viewport_width_23c = w;
    state.viewport_height_240 = h;
    state.viewport_width_244 = w;
    state.viewport_height_248 = h;
    state.backbuffer_width = w;
    state.backbuffer_height = h;
    state.windowed_flag = (state.fullscreen == 0u) ? 1u : 0u;
    state.param_1e8 = 0u;
}

bool check_minimum_caps(DeviceCapsState& state,
                        std::uint8_t* vertex_shader_warning,
                        const MinimumCapsHooks& hooks) {
    // Store vertex-shader warning before subsequent reads to preserve aliasing semantics.
    if (vertex_shader_warning != nullptr) {
        *vertex_shader_warning =
            (state.vertex_shader_version < kMinVertexShaderVersion) ? 1u : 0u;
    }

    static constexpr const char kPrefix[] =
        "Graphics card does not meet minimum system requirements.\n\n";
    static constexpr std::uint32_t kPrefixLength = 58u;

    const char* reason = nullptr;
    std::uint32_t count = 0u;
    if (state.pixel_shader_version < kMinPixelShaderVersion) {
        reason = "Pixel Shader v3.0 is required.";
        count = 30u;
    } else if ((state.texture_caps & 2u) != 0u && (state.texture_caps & 0x100u) == 0u) {
        reason = "NP2 texture support is required.";
        count = 32u;
    } else if ((state.texture_caps & 0x20u) != 0u) {
        reason = "Non-square texture support is required.";
        count = 39u;
    } else if (state.max_texture_width < kMinTextureDimension ||
               state.max_texture_height < kMinTextureDimension) {
        reason = "4096x4096 textures required";
        count = 27u;
    } else if (state.simultaneous_render_targets < kMinSimultaneousRenderTargets) {
        // Original uses NUL-scanning wrappers and the literal "targers" spelling here.
        assign_caps_terminated(state, kPrefix, hooks);
        append_caps_terminated(
            state, "At least 3 simultaneous render targers are required.", hooks);
        return false;
    } else {
        return true; // Existing diagnostic is deliberately retained.
    }

    assign_caps_range(state, kPrefix, kPrefixLength, hooks);
    append_caps_range(state, reason, count, hooks);
    return false;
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

void apply_window_frame_offset(WindowState& window, const WindowFrameHooks& hooks) {
    if (hooks.load_library == nullptr) {
        return;
    }
    const std::uint32_t module = hooks.load_library("dwmapi.dll", hooks.user_data);
    if (module == 0u) {
        return;
    }
    WindowFrameQueryFn query =
        (hooks.get_proc_address != nullptr)
            ? hooks.get_proc_address(module, "DwmGetWindowAttribute", hooks.user_data)
            : nullptr;
    if (query != nullptr) {
        WindowRect window_rect{};
        WindowRect frame_bounds{};
        if (hooks.get_window_rect != nullptr) {
            hooks.get_window_rect(window.secondary_window, &window_rect, hooks.user_data);
        }
        const std::int32_t status = query(window.secondary_window,
                                          kDwmwaExtendedFrameBounds,
                                          &frame_bounds,
                                          static_cast<std::uint32_t>(sizeof(WindowRect)),
                                          hooks.user_data);
        if (status >= 0) {
            const std::uint32_t delta =
                static_cast<std::uint32_t>(window_rect.top) -
                static_cast<std::uint32_t>(frame_bounds.top);
            // Interpret wrapped 32-bit subtraction as signed positive (TEST/JLE).
            if (delta != 0u && delta < 0x80000000u) {
                window.vertical_offset += delta;
            }
        }
    }
    if (hooks.free_library != nullptr) {
        hooks.free_library(module, hooks.user_data);
    }
}

void update_secondary_window(WindowState& window,
                             std::uint32_t width,
                             std::uint32_t height,
                             std::uint8_t popup,
                             const SecondaryWindowHooks& hooks) {
    static constexpr char16_t kWindowClass[] = u"Octane5WindowClass";
    static constexpr char16_t kWindowTitle[] = u"Second screen lol";

    if ((width == 0u || height == 0u) && window.secondary_window != 0u) {
        if (hooks.destroy_window != nullptr) {
            hooks.destroy_window(window.secondary_window, hooks.user_data);
        }
        window.secondary_window = 0u;
        return;
    }

    const std::uint32_t style =
        (popup != 0u) ? kWindowStylePopup : kWindowStyleBordered;
    WindowRect adjusted{0, 0, static_cast<std::int32_t>(width), static_cast<std::int32_t>(height)};
    if (hooks.adjust_window_rect != nullptr) {
        hooks.adjust_window_rect(&adjusted, style, 0, hooks.user_data);
    }
    const std::uint32_t outer_width =
        static_cast<std::uint32_t>(adjusted.right) - static_cast<std::uint32_t>(adjusted.left);
    const std::uint32_t outer_height =
        static_cast<std::uint32_t>(adjusted.bottom) - static_cast<std::uint32_t>(adjusted.top);

    if (window.secondary_window == 0u) {
        WindowRect parent{};
        if (hooks.get_window_rect != nullptr) {
            hooks.get_window_rect(window.primary_window, &parent, hooks.user_data);
        }
        const std::uint32_t parent_left = static_cast<std::uint32_t>(parent.left);
        const std::uint32_t parent_top = static_cast<std::uint32_t>(parent.top);
        const std::uint32_t parent_right = static_cast<std::uint32_t>(parent.right);
        const std::uint32_t parent_bottom = static_cast<std::uint32_t>(parent.bottom);

        // Wrapped 32-bit gap followed by signed division by 2 truncating toward zero (CDQ/SUB/SAR).
        const std::uint32_t gap = parent_right - parent_left - outer_width;
        const std::int64_t signed_gap =
            (gap < 0x80000000u) ? static_cast<std::int64_t>(gap)
                                : static_cast<std::int64_t>(gap) - 4294967296LL;
        window.horizontal_offset = static_cast<std::uint32_t>(signed_gap / 2);
        window.vertical_offset = parent_bottom - parent_top;

        if (hooks.create_window != nullptr) {
            window.secondary_window = hooks.create_window(
                0u,
                kWindowClass,
                kWindowTitle,
                style,
                window.horizontal_offset + parent_left,
                window.vertical_offset + parent_top,
                outer_width,
                outer_height,
                0u,
                0u,
                window.instance,
                &window,
                hooks.user_data);
        }
        if (window.secondary_window == 0u) {
            return;
        }
        if (hooks.apply_frame != nullptr) {
            hooks.apply_frame(window, hooks.user_data);
        } else if (hooks.frame_hooks != nullptr) {
            apply_window_frame_offset(window, *hooks.frame_hooks);
        }
        // Reload secondary_window and offsets after frame adjustment.
        if (hooks.set_window_pos != nullptr) {
            hooks.set_window_pos(window.secondary_window,
                                 0xfffffffeu,
                                 window.horizontal_offset + parent_left,
                                 window.vertical_offset + parent_top,
                                 0u,
                                 0u,
                                 5u,
                                 hooks.user_data);
        }
        if (hooks.show_window != nullptr) {
            hooks.show_window(window.secondary_window, 5, hooks.user_data);
        }
    } else {
        if (hooks.set_window_long != nullptr) {
            hooks.set_window_long(window.secondary_window, -16, style, hooks.user_data);
        }
        if (hooks.set_window_pos != nullptr) {
            hooks.set_window_pos(window.secondary_window,
                                 0xfffffffeu,
                                 (popup != 0u) ? 0u : 0x80000000u,
                                 (popup != 0u) ? 0u : 0x80000000u,
                                 outer_width,
                                 outer_height,
                                 (popup != 0u) ? 0x62u : 0x60u,
                                 hooks.user_data);
        }
    }
}

std::int32_t allocate_scratch_buffer(ScratchBuffer& buffer,
                                     GraphicsDevice* requested_device,
                                     std::uint8_t dynamic,
                                     std::uint32_t bytes,
                                     std::uint32_t count) {
    if (requested_device == nullptr || requested_device->vtable == nullptr ||
        requested_device->vtable->create_vertex_buffer == nullptr ||
        requested_device->vtable->create_index_buffer == nullptr) {
        return -1;
    }
    const std::uint32_t usage = (dynamic != 0u) ? kBufferUsageDynamic : kBufferUsageStatic;
    std::int32_t result = requested_device->vtable->create_vertex_buffer(
        requested_device, bytes, usage, 0u, 0u, &buffer.vertex_buffer, nullptr);
    if (result < 0) {
        return result;
    }
    const std::uint32_t index_bytes = static_cast<std::uint32_t>(count << 2);
    result = requested_device->vtable->create_index_buffer(
        requested_device, index_bytes, usage, kFormatIndex32, 0u, &buffer.index_buffer, nullptr);
    if (result < 0) {
        release_com(buffer.vertex_buffer);
        buffer.vertex_buffer = nullptr;
        return result;
    }
    buffer.device = requested_device;
    if (requested_device->vtable->add_ref != nullptr) {
        requested_device->vtable->add_ref(requested_device);
    }
    buffer.vertex_bytes = bytes;
    buffer.index_count = count;
    buffer.vertex_cursor = 0u;
    buffer.index_cursor = 0u;
    return 0;
}

void release_scratch_buffer(ScratchBuffer& buffer) {
    // Retain exact load-before-clear order so each COM Release observes its own slot
    // still populated and mutations to the next slot take effect.
    release_com(buffer.index_buffer);
    ComResource* next_vb = buffer.vertex_buffer;
    buffer.index_buffer = nullptr;
    release_com(next_vb);
    GraphicsDevice* next_dev = buffer.device;
    buffer.vertex_buffer = nullptr;
    if (next_dev != nullptr && next_dev->vtable != nullptr &&
        next_dev->vtable->release != nullptr) {
        next_dev->vtable->release(next_dev);
    }
    buffer.device = nullptr;
    buffer.vertex_cursor = 0u;
    buffer.index_cursor = 0u;
    buffer.vertex_bytes = 0u;
    buffer.index_count = 0u;
}

bool release_graphics_entry(GraphicsEntry& entry, bool force) {
    if (entry.resource != nullptr && (entry.ownership == 0u || force)) {
        if (force) {
            while (entry.resource != nullptr &&
                   graphics_reference_base(entry.resource)->references > 1u) {
                decrement_graphics_reference(entry.resource);
            }
        }
        if (entry.resource != nullptr) {
            decrement_graphics_reference(entry.resource);
            entry.resource = nullptr; // Even a destructor's replacement is overwritten.
        }
    }
    return entry.resource == nullptr;
}

void release_all_graphics_entries(GraphicsEntryTable& table,
                                  std::uint32_t unused,
                                  const GraphicsEntryReleaseHooks& hooks) {
    (void)unused;
    const std::uint32_t count = graphics_entry_count(table);
    for (std::uint32_t index = 0; index < count; ++index) {
        if (graphics_entry_count(table) <= index) {
            if (hooks.range_error != nullptr) {
                hooks.range_error(hooks.user_data);
            }
            return;
        }
        // Re-read table.begin on each iteration in case destruction relocates the table.
        GraphicsEntry& entry = table.begin[index];
        if (hooks.release_entry != nullptr) {
            hooks.release_entry(entry, true, hooks.user_data);
        } else {
            release_graphics_entry(entry, true);
        }
    }
}

namespace {

inline void volatile_copy_word4(std::uint8_t* dst, const std::uint8_t* src) {
    std::uint8_t tmp[4];
    for (unsigned i = 0; i != 4u; ++i) {
        tmp[i] = static_cast<const volatile std::uint8_t*>(src)[i];
    }
    for (unsigned i = 0; i != 4u; ++i) {
        static_cast<volatile std::uint8_t*>(dst)[i] = tmp[i];
    }
}

inline void volatile_copy_block8(std::uint8_t* dst, const std::uint8_t* src) {
    std::uint8_t tmp[8];
    for (unsigned i = 0; i != 8u; ++i) {
        tmp[i] = static_cast<const volatile std::uint8_t*>(src)[i];
    }
    for (unsigned i = 0; i != 8u; ++i) {
        static_cast<volatile std::uint8_t*>(dst)[i] = tmp[i];
    }
}

inline void volatile_copy_block16(std::uint8_t* dst, const std::uint8_t* src) {
    std::uint8_t tmp[16];
    for (unsigned i = 0; i != 16u; ++i) {
        tmp[i] = static_cast<const volatile std::uint8_t*>(src)[i];
    }
    for (unsigned i = 0; i != 16u; ++i) {
        static_cast<volatile std::uint8_t*>(dst)[i] = tmp[i];
    }
}

inline void zero_then_copy_48(std::uint8_t* dst, const std::uint8_t* src) {
    // Do not eliminate zeroing: src may overlap or coincide with dst.
    for (unsigned i = 0; i != 48u; ++i) {
        static_cast<volatile std::uint8_t*>(dst)[i] = 0u;
    }
    for (unsigned offset = 0; offset != 48u; offset += 16u) {
        volatile_copy_block16(dst + offset, src + offset);
    }
}

std::uint8_t* allocate_graphics_vector_storage(std::uint32_t count,
                                               std::uint32_t stride,
                                               std::uint32_t max_count,
                                               const GraphicsVectorHooks& hooks) {
    std::uint8_t* result = nullptr;
    if (count != 0u) {
        if (count <= max_count) {
            const std::uint32_t bytes = count * stride;
            void* raw = (hooks.allocate != nullptr)
                            ? hooks.allocate(bytes, hooks.user_data)
                            : ::operator new(static_cast<std::size_t>(bytes), std::nothrow);
            result = static_cast<std::uint8_t*>(raw);
        }
        if (result == nullptr && hooks.on_allocation_failure != nullptr) {
            hooks.on_allocation_failure(hooks.user_data);
        }
    }
    return result;
}

void deallocate_graphics_vector_storage(void* ptr, const GraphicsVectorHooks& hooks) {
    if (hooks.deallocate != nullptr) {
        hooks.deallocate(ptr, hooks.user_data);
    } else {
        ::operator delete(ptr);
    }
}

} // namespace

Record48* construct_record48_zero_copy(Record48& out, const void* source) {
    zero_then_copy_48(reinterpret_cast<std::uint8_t*>(out.words),
                      static_cast<const std::uint8_t*>(source));
    return &out;
}

std::uintptr_t copy_graphics_slot16_range(const void* first,
                                          const void* last,
                                          void* destination) {
    std::uintptr_t src = reinterpret_cast<std::uintptr_t>(first);
    const std::uintptr_t end = reinterpret_cast<std::uintptr_t>(last);
    std::uintptr_t dst = reinterpret_cast<std::uintptr_t>(destination);
    while (src != end) {
        if (dst != 0u) {
            volatile_copy_block16(reinterpret_cast<std::uint8_t*>(dst),
                                  reinterpret_cast<const std::uint8_t*>(src));
        }
        src += kGraphicsSlot16Stride;
        dst += kGraphicsSlot16Stride;
    }
    return dst;
}

GraphicsRecord68* copy_graphics_record68_range(const GraphicsRecord68* begin,
                                               const GraphicsRecord68* end,
                                               GraphicsRecord68* destination) {
    std::uintptr_t src = reinterpret_cast<std::uintptr_t>(begin);
    const std::uintptr_t limit = reinterpret_cast<std::uintptr_t>(end);
    std::uintptr_t dst = reinterpret_cast<std::uintptr_t>(destination);
    while (src != limit) {
        if (dst != 0u) {
            auto* const dst_bytes = reinterpret_cast<std::uint8_t*>(dst);
            const auto* const src_bytes = reinterpret_cast<const std::uint8_t*>(src);
            volatile_copy_word4(dst_bytes, src_bytes);
            zero_then_copy_48(dst_bytes + 4u, src_bytes + 4u);
            for (unsigned offset = 52u; offset != 68u; offset += 4u) {
                volatile_copy_word4(dst_bytes + offset, src_bytes + offset);
            }
        }
        src += kGraphicsRecord68Stride;
        dst += kGraphicsRecord68Stride;
    }
    return reinterpret_cast<GraphicsRecord68*>(dst);
}

void allocate_graphics_slot16_vector(GraphicsSlot16Vector& vec,
                                     std::uint32_t count,
                                     const GraphicsVectorHooks& hooks) {
    std::uint8_t* const storage = allocate_graphics_vector_storage(
        count, kGraphicsSlot16Stride, kGraphicsSlot16MaxCount, hooks);
    copy_graphics_slot16_range(vec.begin, vec.end, storage);

    const std::uintptr_t old_begin = reinterpret_cast<std::uintptr_t>(vec.begin);
    const std::uint32_t old_bytes =
        static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(vec.end) - old_begin);
    if (vec.begin != nullptr) {
        deallocate_graphics_vector_storage(vec.begin, hooks);
    }

    const std::uintptr_t base = reinterpret_cast<std::uintptr_t>(storage);
    vec.end = reinterpret_cast<std::uint8_t*>(base + (old_bytes & 0xfffffff0u));
    vec.capacity_end =
        reinterpret_cast<std::uint8_t*>(base + static_cast<std::uint32_t>(count * kGraphicsSlot16Stride));
    vec.begin = storage;
}

void allocate_graphics_record68_vector(GraphicsRecord68Vector& vec,
                                       std::uint32_t count,
                                       const GraphicsVectorHooks& hooks) {
    std::uint8_t* const storage = allocate_graphics_vector_storage(
        count, kGraphicsRecord68Stride, kGraphicsRecord68MaxCount, hooks);
    copy_graphics_record68_range(reinterpret_cast<const GraphicsRecord68*>(vec.begin),
                                 reinterpret_cast<const GraphicsRecord68*>(vec.end),
                                 reinterpret_cast<GraphicsRecord68*>(storage));

    const std::uintptr_t old_begin = reinterpret_cast<std::uintptr_t>(vec.begin);
    const std::uint32_t difference =
        static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(vec.end) - old_begin);
    // Original x86 treats the difference as signed and truncates toward zero.
    const bool negative = (difference & 0x80000000u) != 0u;
    const std::uint32_t magnitude = negative ? (0u - difference) : difference;
    const std::uint32_t quotient = magnitude / kGraphicsRecord68Stride;
    const std::uint32_t used = negative ? (0u - quotient) : quotient;

    if (vec.begin != nullptr) {
        deallocate_graphics_vector_storage(vec.begin, hooks);
    }

    const std::uintptr_t base = reinterpret_cast<std::uintptr_t>(storage);
    vec.begin = storage;
    vec.capacity_end =
        reinterpret_cast<std::uint8_t*>(base + static_cast<std::uint32_t>(count * kGraphicsRecord68Stride));
    vec.end = reinterpret_cast<std::uint8_t*>(base + static_cast<std::uint32_t>(used * kGraphicsRecord68Stride));
}

void pump_window_messages(const MessagePumpHooks& hooks) {
    auto* const peek = hooks.peek;
    if (peek == nullptr) {
        return;
    }

    WindowMessage message{};
    if (peek(&message, 0u, 0u, 0u, 1u, hooks.user_data) != 0) {
        // Original caches DispatchMessageA and TranslateMessage after the first
        // nonzero PeekMessageA poll.
        auto* const dispatch = hooks.dispatch;
        auto* const translate = hooks.translate;
        do {
            if (translate != nullptr) {
                translate(&message, hooks.user_data);
            }
            if (dispatch != nullptr) {
                dispatch(&message, hooks.user_data);
            }
        } while (peek(&message, 0u, 0u, 0u, 1u, hooks.user_data) != 0);
    }
}

void update_model_viewer_transform(ModelViewer& viewer, const ModelViewerHooks& hooks) {
    ModelViewerCamera* const camera = (viewer.root != nullptr) ? viewer.root->camera : nullptr;
    if (viewer.transform.update != nullptr) {
        viewer.transform.update(
            &viewer.transform, viewer.elapsed, 1, 0, 0, viewer.transform.user_data);
    }

    if (camera != nullptr) {
        for (unsigned block = 0u; block < 3u; ++block) {
            volatile_copy_block16(camera->matrix + block * 16u,
                                  viewer.transform.matrix + block * 16u);
        }
    }

    if (viewer.hide_diagnostics == 0u && camera != nullptr && hooks.get_debug_output != nullptr) {
        float pos[3]{};
        std::memcpy(pos, camera->matrix + kCameraPosMatrixOffset, sizeof(pos));
        ModelViewerDebugOutput* output = hooks.get_debug_output(hooks.user_data);
        if (output != nullptr && output->print != nullptr) {
            output->print(output,
                          2,
                          9,
                          10,
                          "Cam Pos: %.2f %.2f %.2f",
                          static_cast<double>(pos[0]),
                          static_cast<double>(pos[1]),
                          static_cast<double>(pos[2]),
                          output->user_data);
        }

        // First print may mutate both camera->matrix and the debug output object.
        float dir[3]{};
        std::memcpy(dir, camera->matrix + kCameraDirMatrixOffset, sizeof(dir));
        output = hooks.get_debug_output(hooks.user_data);
        if (output != nullptr && output->print != nullptr) {
            output->print(output,
                          2,
                          10,
                          10,
                          "Cam Dir: %.2f %.2f %.2f",
                          static_cast<double>(dir[0]),
                          static_cast<double>(dir[1]),
                          static_cast<double>(dir[2]),
                          output->user_data);
        }
    }
}

std::uint32_t select_record24_growth_capacity(const VectorHeader32& header,
                                              std::uint32_t required) {
    const std::uint32_t distance = header.capacity_end - header.begin;
    // Interpret wrapped 32-bit subtraction as signed without relying on UB.
    const std::int32_t signed_distance =
        (distance <= 0x7fffffffu)
            ? static_cast<std::int32_t>(distance)
            : (-1 - static_cast<std::int32_t>(0xffffffffu - distance));
    const std::uint32_t capacity = static_cast<std::uint32_t>(signed_distance / 24);
    const std::uint32_t half = capacity >> 1u;
    std::uint32_t candidate = 0u;
    if (kRecord24MaxCount - half >= capacity) {
        candidate = capacity + half;
    }
    return (candidate < required) ? required : candidate;
}

void* allocate_record24_storage(std::uint32_t count, const GraphicsVectorHooks& hooks) {
    return allocate_graphics_vector_storage(count, kRecord24Stride, kRecord24MaxCount, hooks);
}

std::uint8_t* copy_record24_range(const void* first,
                                  const void* last,
                                  void* destination) {
    std::uintptr_t src = reinterpret_cast<std::uintptr_t>(first);
    const std::uintptr_t end = reinterpret_cast<std::uintptr_t>(last);
    std::uintptr_t dst = reinterpret_cast<std::uintptr_t>(destination);
    while (src != end) {
        if (dst != 0u) {
            const auto* const in = reinterpret_cast<const std::uint8_t*>(src);
            auto* const out = reinterpret_cast<std::uint8_t*>(dst);
            volatile_copy_block16(out, in);
            volatile_copy_block8(out + 16u, in + 16u);
        }
        src += kRecord24Stride;
        dst += kRecord24Stride;
    }
    return reinterpret_cast<std::uint8_t*>(dst);
}

void rotate_record24_range(std::uint8_t* first,
                           std::uint8_t* middle,
                           std::uint8_t* last) {
    const std::int32_t shift = static_cast<std::int32_t>(middle - first) / 24;
    const std::int32_t count = static_cast<std::int32_t>(last - first) / 24;
    std::int32_t cycles = count;
    std::int32_t remainder = shift;
    while (remainder != 0) {
        const std::int32_t next = cycles % remainder;
        cycles = remainder;
        remainder = next;
    }
    if (cycles >= count || cycles <= 0) {
        return;
    }

    // Preserve original descending representatives gcd, ..., 1 and swap order.
    const std::ptrdiff_t stride = static_cast<std::ptrdiff_t>(shift) * 24;
    for (std::int32_t cycle = cycles; cycle > 0; --cycle) {
        std::uint8_t* const start = first + static_cast<std::ptrdiff_t>(cycle) * 24;
        std::uint8_t* next = start + stride;
        if (next == last) {
            next = first;
        }
        std::uint8_t* current = start;
        do {
            std::uint8_t saved[24];
            for (unsigned i = 0; i < 24u; ++i) {
                saved[i] = current[i];
            }
            for (unsigned i = 0; i < 24u; ++i) {
                current[i] = next[i];
            }
            for (unsigned i = 0; i < 24u; ++i) {
                next[i] = saved[i];
            }
            current = next;
            const std::int32_t remaining = static_cast<std::int32_t>(last - next) / 24;
            if (shift < remaining) {
                next += stride;
            } else {
                next = first + static_cast<std::ptrdiff_t>(shift - remaining) * 24;
            }
        } while (next != start);
    }
}

void append_record24(Record24Vector& vec,
                     const void* source,
                     const Record24AppendHooks& hooks) {
    const std::uintptr_t address = reinterpret_cast<std::uintptr_t>(source);
    const std::uintptr_t first = reinterpret_cast<std::uintptr_t>(vec.begin);
    const bool internal =
        (address >= first) && (address < reinterpret_cast<std::uintptr_t>(vec.end));
    std::ptrdiff_t index = 0;
    if (internal) {
        // Interior byte pointers round down to a 24-byte record boundary before rebasing.
        index = static_cast<std::ptrdiff_t>(address - first) /
                static_cast<std::ptrdiff_t>(kRecord24Stride);
    }
    if (vec.end == vec.capacity_end && hooks.grow != nullptr) {
        hooks.grow(vec, vec.end, hooks.user_data);
    }
    const auto* input = static_cast<const std::uint8_t*>(source);
    if (internal) {
        input = vec.begin + index * static_cast<std::ptrdiff_t>(kRecord24Stride);
    }
    if (vec.end != nullptr) {
        volatile_copy_block16(vec.end, input);
        volatile_copy_block8(vec.end + 16u, input + 16u);
    }
    // Integer arithmetic preserves null-end advancement (0 -> 24) without null pointer UB.
    vec.end = reinterpret_cast<std::uint8_t*>(
        reinterpret_cast<std::uintptr_t>(vec.end) + kRecord24Stride);
}

Record28** erase_record28_range(Record28Vector& vec,
                                Record28** result,
                                Record28* first,
                                Record28* last) {
    if (first == vec.begin && last == vec.end) {
        vec.end = vec.begin;
    } else if (first != last) {
        Record28* dst = first;
        Record28* src = last;
        Record28* const old_end = vec.end;
        while (src != old_end) {
            *dst = *src;
            ++src;
            ++dst;
        }
        vec.end = dst;
    }
    *result = first;
    return result;
}

Record44* copy_record44_range(const Record44* begin,
                              const Record44* end,
                              Record44* destination) {
    while (begin != end) {
        destination->word0 = begin->word0;
        destination->word4 = begin->word4;
        destination->word8 = begin->word8;
        destination->word12 = begin->word12;
        destination->word16 = begin->word16;
        destination->word20 = begin->word20;
        destination->byte24 = begin->byte24;
        destination->word28 = begin->word28;
        destination->word32 = begin->word32;
        destination->word36 = begin->word36;
        destination->word40 = begin->word40;
        ++begin;
        ++destination;
    }
    return destination;
}

RetainedRecord48* copy_retain_record48(RetainedRecord48& dst,
                                       const RetainedRecord48& src) {
    for (unsigned i = 0; i != 4u; ++i) {
        RetainedRecordHeader* const value = src.retained[i];
        dst.retained[i] = value;
        if (value != nullptr) {
            ++value->references;
        }
    }
    for (unsigned i = 0; i != 8u; ++i) {
        dst.words[i] = src.words[i];
    }
    return &dst;
}

RetainedRecord48* copy_retain_record48_range(const RetainedRecord48* first,
                                             const RetainedRecord48* last,
                                             RetainedRecord48* destination) {
    std::uintptr_t src = reinterpret_cast<std::uintptr_t>(first);
    const std::uintptr_t end = reinterpret_cast<std::uintptr_t>(last);
    std::uintptr_t dst = reinterpret_cast<std::uintptr_t>(destination);
    while (src != end) {
        if (dst != 0u) {
            copy_retain_record48(*reinterpret_cast<RetainedRecord48*>(dst),
                                 *reinterpret_cast<const RetainedRecord48*>(src));
        }
        src += sizeof(RetainedRecord48);
        dst += sizeof(RetainedRecord48);
    }
    return reinterpret_cast<RetainedRecord48*>(dst);
}

void default_construct_record48_range(PartialRecord48* first, std::uint32_t count) {
    std::uintptr_t address = reinterpret_cast<std::uintptr_t>(first);
    while (count != 0u) {
        if (address != 0u) {
            auto* const record = reinterpret_cast<PartialRecord48*>(address);
            for (unsigned i = 0; i != 9u; ++i) {
                record->zeroed_words[i] = 0u;
            }
            record->zeroed_word40 = 0u;
            record->zeroed_byte44 = 0u;
        }
        address += sizeof(PartialRecord48);
        --count;
    }
}

Record68* copy_construct_record68(Record68& dst, const Record68& src) {
    auto* const dst_bytes = reinterpret_cast<std::uint8_t*>(dst.fields);
    const auto* const src_bytes = reinterpret_cast<const std::uint8_t*>(src.fields);
    for (unsigned offset = 0u; offset != 52u; offset += 4u) {
        volatile_copy_word4(dst_bytes + offset, src_bytes + offset);
    }
    // Original MOVDQU snapshots all 16 tail bytes before writing any of them.
    volatile_copy_block16(dst_bytes + 52u, src_bytes + 52u);
    return &dst;
}

Record68* copy_record68_range(const Record68* first,
                              const Record68* last,
                              Record68* destination) {
    std::uintptr_t src = reinterpret_cast<std::uintptr_t>(first);
    const std::uintptr_t end = reinterpret_cast<std::uintptr_t>(last);
    std::uintptr_t dst = reinterpret_cast<std::uintptr_t>(destination);
    while (src != end) {
        if (dst != 0u) {
            copy_construct_record68(*reinterpret_cast<Record68*>(dst),
                                    *reinterpret_cast<const Record68*>(src));
        }
        src += sizeof(Record68);
        dst += sizeof(Record68);
    }
    return reinterpret_cast<Record68*>(dst);
}

// ---------------------------------------------------------------------------
// Consolidated Native Graphics Shutdown, Table Disposal, Range Destroy,
// and Window Cleanup Routines (10)
// ---------------------------------------------------------------------------

namespace {

GraphicsResourceManagerShell* ensure_graphics_resource_manager(
    GraphicsResourceManagerShell*& manager_slot,
    std::uint32_t metadata_va,
    const GraphicsRangeDestroyHooks& hooks) {
    GraphicsResourceManagerShell* manager = manager_slot;
    if (manager != nullptr) {
        return manager;
    }
    if (hooks.allocate_manager != nullptr) {
        manager = hooks.allocate_manager(kGraphicsResourceManagerNativeBytes, hooks.user_data);
    }
    if (manager != nullptr) {
        manager->head_guard_word = kGraphicsResourceManagerGuardWord;
        manager->head_guard_byte = kGraphicsResourceManagerGuardByte;
        manager->metadata_va = metadata_va;
        if (hooks.construct_manager != nullptr) {
            hooks.construct_manager(*manager, metadata_va, hooks.user_data);
        }
        manager->tail_guard_word = kGraphicsResourceManagerGuardWord;
        manager->tail_guard_byte = kGraphicsResourceManagerGuardByte;
    }
    manager_slot = manager;
    return manager;
}

void destroy_graphics_entry_range_impl(GraphicsEntry* begin,
                                       GraphicsEntry* end,
                                       GraphicsResourceManagerShell*& manager_slot,
                                       std::uint32_t metadata_va,
                                       const GraphicsRangeDestroyHooks& hooks) {
    for (GraphicsEntry* entry = begin; entry != end; ++entry) {
        if (entry->resource != nullptr) {
            decrement_graphics_reference(entry->resource);
        }
        const std::int32_t handle = static_cast<std::int32_t>(entry->unknown);
        if (handle < 0) {
            continue;
        }
        GraphicsResourceManagerShell* manager =
            ensure_graphics_resource_manager(manager_slot, metadata_va, hooks);
        if (manager != nullptr &&
            manager->handle_to_dense != nullptr &&
            manager->records != nullptr) {
            const std::int32_t dense = static_cast<std::int32_t>(manager->handle_to_dense[handle]);
            // Unsigned decrement mirrors original `dec DWORD PTR [eax+ecx*8+0x4]`.
            --manager->records[dense].references;
            if (manager->records[dense].references == 0u) {
                // Reload handle and manager slot on the zero-count path (matching original).
                const std::int32_t remove_index = static_cast<std::int32_t>(entry->unknown);
                GraphicsResourceManagerShell* remove_manager =
                    ensure_graphics_resource_manager(manager_slot, metadata_va, hooks);
                if (remove_manager != nullptr && hooks.remove_handle != nullptr) {
                    hooks.remove_handle(*remove_manager, remove_index, hooks.user_data);
                }
            }
        }
        entry->unknown = 0xffffffffu;
    }
}

using RangeDestroyFn = void (*)(GraphicsEntry* begin,
                                GraphicsEntry* end,
                                GraphicsResourceManagerShell*& manager_slot,
                                const GraphicsRangeDestroyHooks& hooks);

void dispose_graphics_table_impl(GraphicsEntryTable*& table_slot,
                                 GraphicsResourceManagerShell*& manager_slot,
                                 RangeDestroyFn default_range_destroy,
                                 const GraphicsTableDisposeHooks& hooks) {
    GraphicsEntryTable* const table = table_slot;
    if (table != nullptr) {
        if (table->begin != nullptr) {
            if (hooks.destroy_range != nullptr) {
                hooks.destroy_range(table->begin, table->end, hooks.user_data);
            } else {
                default_range_destroy(table->begin, table->end, manager_slot, hooks.range_hooks);
            }
            // Reload table->begin after range destruction before freeing storage.
            if (hooks.delete_storage != nullptr) {
                hooks.delete_storage(table->begin, hooks.user_data);
            }
            table->begin = nullptr;
            table->end = nullptr;
            table->capacity = nullptr;
        }
        if (hooks.delete_table != nullptr) {
            hooks.delete_table(table, hooks.user_data);
        } else if (hooks.delete_storage != nullptr) {
            hooks.delete_storage(table, hooks.user_data);
        }
    }
    table_slot = nullptr;
}

inline void destroy_owned_object(GraphicsOwnedObject* object) {
    if (object != nullptr && object->destroy != nullptr) {
        object->destroy(object, 1u);
    }
}

GraphicsEntryTable* ensure_shutdown_entry_table(GraphicsEntryTable*& slot,
                                                const GraphicsShutdownHooks& hooks) {
    GraphicsEntryTable* table = slot;
    if (table != nullptr) {
        return table;
    }
    if (hooks.allocate_table != nullptr) {
        GraphicsEntryTableSlot* allocated =
            hooks.allocate_table(kGraphicsEntryTableNativeBytes, hooks.user_data);
        if (allocated != nullptr) {
            allocated->table.begin = nullptr;
            allocated->table.end = nullptr;
            allocated->table.capacity = nullptr;
            allocated->reserved_0c = 0u;
            table = &allocated->table;
        }
    }
    slot = table;
    return table;
}

GraphicsTableDisposeHooks resolve_table_dispose_hooks(const GraphicsTableDisposeHooks& specific,
                                                      const GraphicsShutdownHooks& parent) {
    if (specific.destroy_range == nullptr &&
        specific.delete_storage == nullptr &&
        specific.delete_table == nullptr &&
        specific.user_data == nullptr &&
        parent.delete_storage != nullptr) {
        GraphicsTableDisposeHooks resolved = specific;
        resolved.delete_storage = parent.delete_storage;
        resolved.user_data = parent.user_data;
        return resolved;
    }
    return specific;
}

} // namespace

void destroy_graphics_range_430(GraphicsEntry* begin,
                                GraphicsEntry* end,
                                GraphicsResourceManagerShell*& animation_manager,
                                const GraphicsRangeDestroyHooks& hooks) {
    destroy_graphics_entry_range_impl(
        begin, end, animation_manager, kAnimationResourceMetadataVa, hooks);
}

void destroy_graphics_range_434(GraphicsEntry* begin,
                                GraphicsEntry* end,
                                GraphicsResourceManagerShell*& model_manager,
                                const GraphicsRangeDestroyHooks& hooks) {
    destroy_graphics_entry_range_impl(
        begin, end, model_manager, kModelResourceMetadataVa, hooks);
}

void destroy_graphics_range_438(GraphicsEntry* begin,
                                GraphicsEntry* end,
                                GraphicsResourceManagerShell*& texture_manager,
                                const GraphicsRangeDestroyHooks& hooks) {
    destroy_graphics_entry_range_impl(
        begin, end, texture_manager, kTextureResourceMetadataVa, hooks);
}

void dispose_graphics_table_42c(GraphicsEntryTable*& table_slot,
                                GraphicsResourceManagerShell*& model_manager,
                                const GraphicsTableDisposeHooks& hooks) {
    dispose_graphics_table_impl(
        table_slot, model_manager, destroy_graphics_range_434, hooks);
}

void dispose_graphics_table_430(GraphicsEntryTable*& table_slot,
                                GraphicsResourceManagerShell*& animation_manager,
                                const GraphicsTableDisposeHooks& hooks) {
    dispose_graphics_table_impl(
        table_slot, animation_manager, destroy_graphics_range_430, hooks);
}

void dispose_graphics_table_434(GraphicsEntryTable*& table_slot,
                                GraphicsResourceManagerShell*& model_manager,
                                const GraphicsTableDisposeHooks& hooks) {
    dispose_graphics_table_impl(
        table_slot, model_manager, destroy_graphics_range_434, hooks);
}

void dispose_graphics_table_438(GraphicsEntryTable*& table_slot,
                                GraphicsResourceManagerShell*& texture_manager,
                                const GraphicsTableDisposeHooks& hooks) {
    dispose_graphics_table_impl(
        table_slot, texture_manager, destroy_graphics_range_438, hooks);
}

void destroy_shutdown_buffer_records(ShutdownBufferRecords& records,
                                     const ShutdownBufferRecordsHooks& hooks) {
    for (std::size_t idx = 3; idx-- != 0;) {
        ShutdownBufferRecord& record = records.records[idx];
        if (record.begin != nullptr) {
            if (hooks.delete_storage != nullptr) {
                hooks.delete_storage(record.begin, hooks.user_data);
            }
            record.begin = nullptr;
            record.end = nullptr;
            record.capacity = nullptr;
        }
    }
}

void cleanup_window_handles(WindowState& window, const WindowCleanupHooks& hooks) {
    if (window.primary_window != 0u && hooks.destroy_window != nullptr) {
        hooks.destroy_window(window.primary_window, hooks.user_data);
    }
    window.primary_window = 0u;

    if (window.secondary_window != 0u && hooks.destroy_window != nullptr) {
        hooks.destroy_window(window.secondary_window, hooks.user_data);
    }
    window.secondary_window = 0u;

    if (window.instance != 0u && hooks.unregister_class != nullptr) {
        hooks.unregister_class(kWindowClassName, window.instance, hooks.user_data);
    }
    window.instance = 0u;
}

void shutdown_graphics(GraphicsShutdownState& state,
                       GraphicsShutdownGlobals& globals,
                       const GraphicsShutdownHooks& hooks) {
    // Preserve exact load-before-clear order from VA 0x4a08e0..0x4a0ae1 so
    // deleting destructors observe live slots and mutations to later slots apply.
    GraphicsOwnedObject* obj_bfcd10 = globals.object_bfcd10;
    state.shutting_down_50 = 1u;
    destroy_owned_object(obj_bfcd10);

    GraphicsOwnedObject* shader_mgr = globals.shader_manager_bfcd04;
    globals.object_bfcd10 = nullptr;
    destroy_owned_object(shader_mgr);

    ShutdownBufferRecords* buf_records = globals.shutdown_buffers_bfcc70;
    globals.shader_manager_bfcd04 = nullptr;
    if (buf_records != nullptr) {
        if (hooks.destroy_shutdown_buffers != nullptr) {
            hooks.destroy_shutdown_buffers(*buf_records, hooks.user_data);
        } else {
            ShutdownBufferRecordsHooks buf_hooks{hooks.delete_storage, hooks.user_data};
            destroy_shutdown_buffer_records(*buf_records, buf_hooks);
        }
        if (hooks.delete_storage != nullptr) {
            hooks.delete_storage(buf_records, hooks.user_data);
        }
    }

    GraphicsOwnedObject* obj_bfcd00 = globals.object_bfcd00;
    globals.shutdown_buffers_bfcc70 = nullptr;
    destroy_owned_object(obj_bfcd00);

    GraphicsOwnedObject* obj_bfcd0c = globals.object_bfcd0c;
    globals.object_bfcd00 = nullptr;
    destroy_owned_object(obj_bfcd0c);

    GraphicsEntryTable* table_434 = globals.table_434;
    globals.object_bfcd0c = nullptr;
    if (table_434 == nullptr) {
        table_434 = ensure_shutdown_entry_table(globals.table_434, hooks);
    }
    if (table_434 != nullptr) {
        if (hooks.release_all_entries != nullptr) {
            hooks.release_all_entries(*table_434, hooks.user_data);
        } else {
            release_all_graphics_entries(*table_434, 0u, hooks.entry_release_hooks);
        }
    }

    GraphicsEntryTable* table_438 = globals.table_438;
    if (table_438 == nullptr) {
        table_438 = ensure_shutdown_entry_table(globals.table_438, hooks);
    }
    if (table_438 != nullptr) {
        if (hooks.release_all_entries != nullptr) {
            hooks.release_all_entries(*table_438, hooks.user_data);
        } else {
            release_all_graphics_entries(*table_438, 0u, hooks.entry_release_hooks);
        }
    }

    // Dispose all four graphics entry tables in exact original order: 42c, 434, 438, 430.
    if (hooks.dispose_table_42c != nullptr) {
        hooks.dispose_table_42c(globals, hooks.user_data);
    } else {
        dispose_graphics_table_42c(
            globals.table_42c,
            globals.model_manager_3e0,
            resolve_table_dispose_hooks(hooks.table_42c_hooks, hooks));
    }
    if (hooks.dispose_table_434 != nullptr) {
        hooks.dispose_table_434(globals, hooks.user_data);
    } else {
        dispose_graphics_table_434(
            globals.table_434,
            globals.model_manager_3e0,
            resolve_table_dispose_hooks(hooks.table_434_hooks, hooks));
    }
    if (hooks.dispose_table_438 != nullptr) {
        hooks.dispose_table_438(globals, hooks.user_data);
    } else {
        dispose_graphics_table_438(
            globals.table_438,
            globals.texture_manager_3f0,
            resolve_table_dispose_hooks(hooks.table_438_hooks, hooks));
    }
    if (hooks.dispose_table_430 != nullptr) {
        hooks.dispose_table_430(globals, hooks.user_data);
    } else {
        dispose_graphics_table_430(
            globals.table_430,
            globals.animation_manager_3dc,
            resolve_table_dispose_hooks(hooks.table_430_hooks, hooks));
    }

    if (hooks.release_scratch != nullptr) {
        hooks.release_scratch(state.scratch_buffer_214, hooks.user_data);
    } else {
        release_scratch_buffer(state.scratch_buffer_214);
    }

    GraphicsShutdownVector* vec_bfcd18 = globals.vector_bfcd18;
    if (vec_bfcd18 != nullptr) {
        if (vec_bfcd18->begin != nullptr) {
            if (hooks.delete_storage != nullptr) {
                hooks.delete_storage(vec_bfcd18->begin, hooks.user_data);
            }
            vec_bfcd18->begin = nullptr;
            vec_bfcd18->end = nullptr;
            vec_bfcd18->capacity = nullptr;
        }
        if (hooks.delete_storage != nullptr) {
            hooks.delete_storage(vec_bfcd18, hooks.user_data);
        }
    }
    globals.vector_bfcd18 = nullptr;

    state.flushing_414 = 1u;
    if (hooks.flush_resources != nullptr) {
        hooks.flush_resources(state, hooks.user_data);
    }

    release_com(state.resource_3a0);
    state.resource_3a0 = nullptr;
    state.flushing_414 = 0u;

    if (hooks.destroy_device_hook != nullptr) {
        hooks.destroy_device_hook(state.device_resources, hooks.user_data);
    } else {
        destroy_device(state.device_resources, hooks.device_destroy_hooks);
    }

    if (globals.window_bfcc28 != nullptr) {
        if (hooks.cleanup_window != nullptr) {
            hooks.cleanup_window(*globals.window_bfcc28, hooks.user_data);
        } else {
            cleanup_window_handles(*globals.window_bfcc28, hooks.window_cleanup_hooks);
        }
    }

    // Unconditionally close handle pairs (+0x460, +0x458) then (+0x464, +0x45c),
    // reading the lower slot before clearing the upper slot just like VA 0x4a0ab4..0x4a0ace.
    for (std::size_t i = 0; i != 2; ++i) {
        if (hooks.close_handle != nullptr) {
            hooks.close_handle(state.handles_458[i + 2u], hooks.user_data);
        }
        const std::uint32_t low_handle = state.handles_458[i];
        state.handles_458[i + 2u] = 0u;
        if (hooks.close_handle != nullptr) {
            hooks.close_handle(low_handle, hooks.user_data);
        }
        state.handles_458[i] = 0u;
    }

    state.initialized_ba0 = 0u;
}

// ---------------------------------------------------------------------------
// Consolidated Native Window, Graphics Config, Target Creation, Device
// Restore, Sampler Bias, and Error Formatting Routines (11)
// ---------------------------------------------------------------------------

namespace {

inline std::uint32_t read_le32(const std::uint8_t* p) {
    return static_cast<std::uint32_t>(p[0]) |
           (static_cast<std::uint32_t>(p[1]) << 8u) |
           (static_cast<std::uint32_t>(p[2]) << 16u) |
           (static_cast<std::uint32_t>(p[3]) << 24u);
}

inline void write_le32(std::uint8_t* p, std::uint32_t v) {
    p[0] = static_cast<std::uint8_t>(v & 0xffu);
    p[1] = static_cast<std::uint8_t>((v >> 8u) & 0xffu);
    p[2] = static_cast<std::uint8_t>((v >> 16u) & 0xffu);
    p[3] = static_cast<std::uint8_t>((v >> 24u) & 0xffu);
}

inline std::uint32_t pack_four_channel_fields(const std::uint32_t* fields) {
    // Matches save_graphics.S pack_fields macro: shift-and-or without masking to 8 bits.
    std::uint32_t packed = fields[3];
    packed = (packed << 8u) | fields[2];
    packed = (packed << 8u) | fields[1];
    packed = (packed << 8u) | fields[0];
    return packed;
}

inline GraphicsSaveDevice* switch_active_save_device(
    GraphicsSaveDevice* save_device,
    GraphicsSaveDevice*& active_save_device) {
    GraphicsSaveDevice* previous = active_save_device;
    if (previous == save_device) {
        previous = nullptr;
    }
    active_save_device = save_device;
    return previous;
}

inline void restore_active_save_device(
    GraphicsSaveDevice* save_device,
    GraphicsSaveDevice* previous,
    GraphicsSaveDevice*& active_save_device) {
    active_save_device = (previous != nullptr) ? previous : save_device;
}

} // namespace

void apply_window_mode(WindowModeState& window,
                       std::int32_t width,
                       std::int32_t height,
                       std::uint8_t fullscreen,
                       const WindowModeHooks& hooks) {
    const std::uint32_t style =
        (fullscreen != 0u) ? kWindowStylePopup : kWindowStyleOverlappedWindow;
    if (hooks.set_window_long != nullptr) {
        hooks.set_window_long(
            window.primary_window, kWindowLongStyleIndex, style, hooks.user_data);
    }

    WindowRect rect{};
    rect.left = 0;
    rect.top = 0;
    rect.right = width;
    rect.bottom = height;
    if (hooks.adjust_window_rect != nullptr) {
        hooks.adjust_window_rect(&rect, style, 0, hooks.user_data);
    }

    const std::uint32_t adj_w_u =
        static_cast<std::uint32_t>(rect.right) - static_cast<std::uint32_t>(rect.left);
    const std::uint32_t adj_h_u =
        static_cast<std::uint32_t>(rect.bottom) - static_cast<std::uint32_t>(rect.top);
    const std::int32_t adj_w = static_cast<std::int32_t>(adj_w_u);
    const std::int32_t adj_h = static_cast<std::int32_t>(adj_h_u);

    if (fullscreen != 0u) {
        if (hooks.set_window_pos != nullptr) {
            hooks.set_window_pos(window.primary_window,
                                 kWindowPosInsertNoTopMost,
                                 0,
                                 0,
                                 adj_w,
                                 adj_h,
                                 kWindowPosFlagsFullscreen,
                                 hooks.user_data);
        }
    } else {
        std::uint32_t monitor = 0u;
        if (hooks.monitor_from_point != nullptr) {
            monitor = hooks.monitor_from_point(
                window.pos_x, window.pos_y, kMonitorDefaultToNearest, hooks.user_data);
        }

        MonitorInfo info{};
        info.cb_size = kMonitorInfoSize;
        std::int32_t got_info = 0;
        if (hooks.get_monitor_info != nullptr) {
            got_info = hooks.get_monitor_info(monitor, &info, hooks.user_data);
        }

        if (got_info != 0) {
            const std::uint32_t work_left = static_cast<std::uint32_t>(info.rc_work.left);
            const std::uint32_t work_top = static_cast<std::uint32_t>(info.rc_work.top);
            const std::uint32_t work_w =
                static_cast<std::uint32_t>(info.rc_work.right) - work_left;
            const std::uint32_t work_h =
                static_cast<std::uint32_t>(info.rc_work.bottom) - work_top;

            // Matches window_mode.S unsigned jbe comparison and wrapping 32-bit clamp.
            const std::uint32_t span_x =
                (static_cast<std::uint32_t>(window.pos_x) - work_left) + adj_w_u;
            if (span_x > work_w) {
                const std::int32_t clamped_x =
                    static_cast<std::int32_t>(work_w + (work_left - adj_w_u));
                window.pos_x = (clamped_x < 0) ? 0 : clamped_x;
            }

            const std::uint32_t span_y =
                (adj_h_u - work_top) + static_cast<std::uint32_t>(window.pos_y);
            if (span_y > work_h) {
                const std::int32_t clamped_y =
                    static_cast<std::int32_t>((work_top - adj_h_u) + work_h);
                window.pos_y = (clamped_y < 0) ? 0 : clamped_y;
            }
        }

        if (hooks.set_window_pos != nullptr) {
            hooks.set_window_pos(window.primary_window,
                                 kWindowPosInsertNoTopMost,
                                 window.pos_x,
                                 window.pos_y,
                                 adj_w,
                                 adj_h,
                                 kWindowPosFlagsWindowed,
                                 hooks.user_data);
        }
    }

    window.fullscreen = fullscreen;
}

std::intptr_t dispatch_window_message(std::uint32_t hwnd,
                                      std::uint32_t message,
                                      std::uintptr_t wparam,
                                      std::uintptr_t lparam,
                                      const WindowDispatchHooks& hooks) {
    if (message == kWindowMessageNcCreate) {
        void* object = nullptr;
        if (lparam != 0u) {
            object = reinterpret_cast<const WindowCreateStruct*>(lparam)->create_params;
        }
        if (hooks.set_window_user_data != nullptr) {
            hooks.set_window_user_data(
                hwnd, kWindowLongUserDataIndex, object, hooks.user_data);
        }
        if (hooks.object_handler != nullptr) {
            return hooks.object_handler(
                object, hwnd, message, wparam, lparam, hooks.user_data);
        }
        return 0;
    }

    void* object = nullptr;
    if (hooks.get_window_user_data != nullptr) {
        object = hooks.get_window_user_data(
            hwnd, kWindowLongUserDataIndex, hooks.user_data);
    }
    if (object != nullptr) {
        if (hooks.object_handler != nullptr) {
            return hooks.object_handler(
                object, hwnd, message, wparam, lparam, hooks.user_data);
        }
        return 0;
    }

    if (hooks.def_window_proc != nullptr) {
        return hooks.def_window_proc(hwnd, message, wparam, lparam, hooks.user_data);
    }
    return 0;
}

void remove_registered_graphics_listener(GraphicsRegisteredList& list,
                                         void* listener,
                                         const GraphicsCriticalSectionHooks& hooks) {
    if (hooks.enter_lock != nullptr) {
        hooks.enter_lock(list.lock_a84, hooks.user_data);
    }

    if (list.begin != nullptr && list.end != nullptr && list.end > list.begin) {
        const std::size_t count = static_cast<std::size_t>(list.end - list.begin);
        for (std::size_t i = 0; i < count; ++i) {
            if (list.begin[i] == listener) {
                const std::size_t remaining = count - i - 1u;
                if (remaining != 0u) {
                    std::memmove(list.begin + i,
                                 list.begin + i + 1u,
                                 remaining * sizeof(void*));
                }
                --list.end;
                break;
            }
        }
    }

    if (hooks.leave_lock != nullptr) {
        hooks.leave_lock(list.lock_a84, hooks.user_data);
    }
}

bool load_graphics_settings(GraphicsConfigState& state,
                            GraphicsSaveDevice* save_device,
                            GraphicsSaveDevice*& active_save_device,
                            const GraphicsLoadHooks& hooks) {
    if (hooks.get_async_key_state != nullptr) {
        const std::uint16_t shift_state =
            hooks.get_async_key_state(kVirtualKeyShift, hooks.user_data);
        if ((shift_state & 0x8000u) != 0u) {
            const std::uint16_t ctrl_state =
                hooks.get_async_key_state(kVirtualKeyControl, hooks.user_data);
            if ((ctrl_state & 0x8000u) != 0u) {
                return false;
            }
        }
    }

    if (save_device == nullptr || save_device->vtable == nullptr) {
        return false;
    }

    GraphicsSaveDevice* const previous =
        switch_active_save_device(save_device, active_save_device);

    const bool opened = (save_device->vtable->open != nullptr) &&
                        save_device->vtable->open(save_device, kGraphicsConfigFilename, 1u);
    if (!opened) {
        restore_active_save_device(save_device, previous, active_save_device);
        return false;
    }

    std::uint8_t record[kGraphicsConfigRecordBytes]{};
    std::uint32_t bytes_read = 0u;
    const bool read_ok =
        (save_device->vtable->read != nullptr) &&
        save_device->vtable->read(
            save_device, 0u, record, kGraphicsConfigRecordBytes, &bytes_read);

    if (!read_ok || bytes_read != kGraphicsConfigRecordBytes) {
        if (save_device->vtable->close != nullptr) {
            save_device->vtable->close(save_device);
        }
        if (save_device->vtable->remove != nullptr) {
            save_device->vtable->remove(save_device, kGraphicsConfigFilename);
        }
        restore_active_save_device(save_device, previous, active_save_device);
        return false;
    }

    if (save_device->vtable->close != nullptr) {
        save_device->vtable->close(save_device);
    }

    const std::uint32_t width = read_le32(record + 0x00u);
    const std::uint32_t height = read_le32(record + 0x04u);
    if (width > kGraphicsConfigMaxDimension || height > kGraphicsConfigMaxDimension) {
        if (save_device->vtable->remove != nullptr) {
            save_device->vtable->remove(save_device, kGraphicsConfigFilename);
        }
        restore_active_save_device(save_device, previous, active_save_device);
        return false;
    }

    if (hooks.set_viewport_size != nullptr) {
        hooks.set_viewport_size(state, width, height, hooks.user_data);
    }

    const std::uint32_t flags = read_le32(record + 0x08u);
    state.fullscreen_4bf = static_cast<std::uint8_t>(flags & 1u);
    state.flag_4ba = static_cast<std::uint8_t>((flags >> 1u) & 1u);
    state.field_9a4 = read_le32(record + 0x0cu);
    state.flag_a5d = static_cast<std::uint8_t>((flags >> 2u) & 1u);
    state.aux_field_260 = read_le32(record + 0x10u);

    const std::uint32_t scale_bits = read_le32(record + 0x14u);
    float scale = 0.0f;
    std::memcpy(&scale, &scale_bits, sizeof(scale));
    if (hooks.resize_resources != nullptr) {
        hooks.resize_resources(scale, true, hooks.user_data);
    }

    for (std::size_t group = 0; group != 3; ++group) {
        const std::uint32_t packed = read_le32(record + 0x18u + group * 4u);
        state.channels_a2c[group * 4u + 0u] = packed & 0xffu;
        state.channels_a2c[group * 4u + 1u] = (packed >> 8u) & 0xffu;
        state.channels_a2c[group * 4u + 2u] = (packed >> 16u) & 0xffu;
        state.channels_a2c[group * 4u + 3u] = (packed >> 24u) & 0xffu;
    }

    restore_active_save_device(save_device, previous, active_save_device);
    return true;
}

bool save_graphics_settings(const GraphicsConfigState& state,
                            GraphicsSaveDevice* save_device,
                            GraphicsSaveDevice*& active_save_device) {
    if (save_device == nullptr || save_device->vtable == nullptr) {
        return false;
    }

    GraphicsSaveDevice* const previous =
        switch_active_save_device(save_device, active_save_device);

    const bool exists = (save_device->vtable->exists != nullptr) &&
                        save_device->vtable->exists(save_device, kGraphicsConfigFilename);
    if (!exists) {
        const bool created =
            (save_device->vtable->create != nullptr) &&
            save_device->vtable->create(
                save_device, kGraphicsConfigFilename, kGraphicsConfigRecordBytes);
        if (!created) {
            restore_active_save_device(save_device, previous, active_save_device);
            return false;
        }
    }

    const bool opened = (save_device->vtable->open != nullptr) &&
                        save_device->vtable->open(save_device, kGraphicsConfigFilename, 2u);
    if (!opened) {
        restore_active_save_device(save_device, previous, active_save_device);
        return false;
    }

    std::uint8_t record[kGraphicsConfigRecordBytes]{};
    write_le32(record + 0x00u, state.backbuffer_width_1b8);
    write_le32(record + 0x04u, state.backbuffer_height_1bc);

    std::uint32_t flags = (state.windowed_1d8 == 0u) ? 1u : 0u;
    if (state.flag_4ba != 0u) {
        flags |= 2u;
    }
    if (state.flag_a5d != 0u) {
        flags |= 4u;
    }
    write_le32(record + 0x08u, flags);
    write_le32(record + 0x0cu, state.field_9a4);
    write_le32(record + 0x10u, state.aux_field_260);

    std::uint32_t scale_bits = 0u;
    std::memcpy(&scale_bits, &state.resource_scale_40, sizeof(scale_bits));
    write_le32(record + 0x14u, scale_bits);

    write_le32(record + 0x18u, pack_four_channel_fields(state.channels_a2c + 0u));
    write_le32(record + 0x1cu, pack_four_channel_fields(state.channels_a2c + 4u));
    write_le32(record + 0x20u, pack_four_channel_fields(state.channels_a2c + 8u));

    const bool written =
        (save_device->vtable->write != nullptr) &&
        save_device->vtable->write(
            save_device, 0u, record, kGraphicsConfigRecordBytes);

    if (save_device->vtable->close != nullptr) {
        save_device->vtable->close(save_device);
    }

    restore_active_save_device(save_device, previous, active_save_device);
    return written;
}

void apply_graphics_command_line_options(GraphicsCommandLineOptionsState& state,
                                         const char* command_line) {
    if (command_line == nullptr) {
        return;
    }

    if (std::strstr(command_line, "-fullscreen") != nullptr) {
        state.fullscreen_4bf = 1u;
    }

    const char* const windowpos = std::strstr(command_line, "-windowpos");
    if (windowpos != nullptr) {
        std::string tail(windowpos + 10);
        if (!tail.empty()) {
            tail.erase(0, 1);
        }
        const std::size_t comma = tail.find(',');
        if (comma != std::string::npos) {
            std::size_t space = tail.find(' ', comma + 1u);
            if (space == std::string::npos) {
                space = tail.size();
            }
            const std::string x_str = tail.substr(0, comma);
            const std::string y_str = tail.substr(comma + 1u, space - comma - 1u);
            state.window_pos_x_20c = static_cast<std::int32_t>(std::atoi(x_str.c_str()));
            state.window_pos_y_210 = static_cast<std::int32_t>(std::atoi(y_str.c_str()));
        }
    }

    if (std::strstr(command_line, "-window") != nullptr) {
        state.fullscreen_4bf = 0u;
    }
}

std::string format_graphics_error_code(std::int32_t error_code,
                                       const GraphicsErrorFormatHooks& hooks) {
    if (hooks.lookup_error_text == nullptr) {
        return {};
    }
    const char* const text = hooks.lookup_error_text(error_code, hooks.user_data);
    if (text == nullptr || text[0] == '\0') {
        return {};
    }
    return std::string(text);
}

bool create_colour_targets(GraphicsRenderTargetsState& state,
                           const GraphicsErrorFormatHooks& hooks) {
    if (state.device_78 == nullptr || state.device_78->vtable == nullptr ||
        state.device_78->vtable->create_texture == nullptr ||
        state.device_78->vtable->create_depth_stencil_surface == nullptr) {
        return false;
    }

    const std::uint32_t width = state.target_width_23c;
    const std::uint32_t height = state.target_height_240;

    for (std::size_t i = 0; i != 2; ++i) {
        const std::int32_t tex_hr = state.device_78->vtable->create_texture(
            state.device_78,
            width,
            height,
            1u,
            1u,
            state.colour_format_1f8,
            0u,
            &state.colour_textures_420[i],
            nullptr);
        if (tex_hr < 0) {
            state.error_54 =
                std::string("Failed to create colour target texture. Error: ") +
                format_graphics_error_code(tex_hr, hooks);
            return false;
        }

        ComResource* const texture = state.colour_textures_420[i];
        if (texture == nullptr || texture->vtable == nullptr ||
            texture->vtable->get_surface_level == nullptr) {
            return false;
        }
        const std::int32_t surf_hr = texture->vtable->get_surface_level(
            texture, 0u, &state.colour_surfaces_428[i]);
        if (surf_hr < 0) {
            state.error_54 =
                std::string("Failed to get colour target surface from texture. Error: ") +
                format_graphics_error_code(surf_hr, hooks);
            return false;
        }
    }

    const std::int32_t depth_hr =
        state.device_78->vtable->create_depth_stencil_surface(
            state.device_78,
            width,
            height,
            state.depth_format_1e0,
            0u,
            0u,
            1u,
            &state.depth_surface_430,
            nullptr);
    if (depth_hr < 0) {
        state.error_54 =
            std::string("Failed to create depth stencil surface. Error: ") +
            format_graphics_error_code(depth_hr, hooks);
        return false;
    }

    return true;
}

bool create_aux_target_b(GraphicsRenderTargetsState& state,
                         const GraphicsErrorFormatHooks& hooks) {
    if (state.aux_b_enabled_a5f == 0u) {
        return true;
    }

    if (state.device_78 == nullptr || state.device_78->vtable == nullptr ||
        state.device_78->vtable->create_texture == nullptr) {
        return false;
    }

    const std::int32_t tex_hr = state.device_78->vtable->create_texture(
        state.device_78,
        state.target_width_23c,
        state.target_height_240,
        1u,
        1u,
        kFormatA8R8G8B8,
        0u,
        &state.aux_b_texture_444,
        nullptr);
    if (tex_hr < 0) {
        state.error_54 =
            std::string("Failed to create effect target texture. Error: ") +
            format_graphics_error_code(tex_hr, hooks);
        return false;
    }

    ComResource* const texture = state.aux_b_texture_444;
    if (texture == nullptr || texture->vtable == nullptr ||
        texture->vtable->get_surface_level == nullptr) {
        return false;
    }
    const std::int32_t surf_hr = texture->vtable->get_surface_level(
        texture, 0u, &state.aux_b_surface_448);
    if (surf_hr < 0) {
        state.error_54 =
            std::string("Failed to get effect target surface from texture. Error: ") +
            format_graphics_error_code(surf_hr, hooks);
        return false;
    }

    return true;
}

bool restore_graphics_device(GraphicsDeviceRestoreState& state,
                             const GraphicsDeviceRestoreHooks& hooks) {
    if (state.device_flag_7c != 0u) {
        return true;
    }

    if (hooks.lock_hooks.enter_lock != nullptr) {
        hooks.lock_hooks.enter_lock(state.lock_a84, hooks.lock_hooks.user_data);
    }

    bool ok = false;
    do {
        if (state.manager_bfcd0c != nullptr &&
            state.manager_bfcd0c->vtable != nullptr &&
            state.manager_bfcd0c->vtable->restore != nullptr) {
            if (!state.manager_bfcd0c->vtable->restore(state.manager_bfcd0c)) {
                break;
            }
        }

        bool listener_failed = false;
        for (std::size_t idx = 0;; ++idx) {
            if (state.registered_begin_a78 == nullptr ||
                state.registered_end_a7c == nullptr ||
                state.registered_end_a7c <= state.registered_begin_a78) {
                break;
            }
            const std::size_t count = static_cast<std::size_t>(
                state.registered_end_a7c - state.registered_begin_a78);
            if (idx >= count) {
                break;
            }
            GraphicsRestorable* const entry = state.registered_begin_a78[idx];
            if (entry != nullptr && entry->vtable != nullptr &&
                entry->vtable->restore != nullptr) {
                if (!entry->vtable->restore(entry)) {
                    listener_failed = true;
                    break;
                }
            }
        }
        if (listener_failed) {
            break;
        }

        if (hooks.create_queries != nullptr) {
            hooks.create_queries(state, hooks.user_data);
        } else if (state.query_state != nullptr) {
            create_device_queries(*state.query_state, hooks.query_hooks);
        }

        if (hooks.create_colour_targets_hook != nullptr) {
            if (!hooks.create_colour_targets_hook(state, hooks.user_data)) {
                break;
            }
        } else if (state.render_targets != nullptr) {
            if (!create_colour_targets(*state.render_targets, hooks.error_hooks)) {
                break;
            }
        }

        if (hooks.create_effect_target != nullptr &&
            !hooks.create_effect_target(state, hooks.user_data)) {
            break;
        }

        if (hooks.create_aux_target_a != nullptr &&
            !hooks.create_aux_target_a(state, hooks.user_data)) {
            break;
        }

        if (hooks.create_aux_target_b_hook != nullptr) {
            if (!hooks.create_aux_target_b_hook(state, hooks.user_data)) {
                break;
            }
        } else if (state.render_targets != nullptr) {
            if (!create_aux_target_b(*state.render_targets, hooks.error_hooks)) {
                break;
            }
        }

        const std::uint8_t dynamic = static_cast<std::uint8_t>(state.flag_9e & 1u);
        std::int32_t scratch_hr = 0;
        if (hooks.allocate_scratch != nullptr) {
            scratch_hr = hooks.allocate_scratch(state.scratch_214,
                                                state.device_78,
                                                dynamic,
                                                kDeviceRestoreScratchVertexBytes,
                                                kDeviceRestoreScratchIndexCount,
                                                hooks.user_data);
        } else {
            scratch_hr = allocate_scratch_buffer(state.scratch_214,
                                                 state.device_78,
                                                 dynamic,
                                                 kDeviceRestoreScratchVertexBytes,
                                                 kDeviceRestoreScratchIndexCount);
        }
        if (scratch_hr < 0) {
            break;
        }

        state.device_lost_a74 = 0u;

        if (hooks.apply_defaults != nullptr) {
            hooks.apply_defaults(state, hooks.user_data);
        } else if (state.cached_state != nullptr) {
            reset_device_defaults(*state.cached_state);
        }

        ok = true;
    } while (false);

    if (hooks.lock_hooks.leave_lock != nullptr) {
        hooks.lock_hooks.leave_lock(state.lock_a84, hooks.lock_hooks.user_data);
    }

    return ok;
}

void update_device_sampler_bias(DeviceSamplerBiasState& state,
                                std::uint32_t sampler,
                                std::uint32_t unused_arg,
                                std::uint32_t value_bits,
                                const DeviceSamplerBiasHooks& hooks) {
    (void)unused_arg;
    if (state.enabled_9a8 == 0u || sampler >= DeviceSamplerBiasState::kSamplerCount) {
        return;
    }

    // Exact uint32 -> binary64 (0xa071b0 bias) -> binary32 conversion.
    const float target_float = static_cast<float>(static_cast<double>(value_bits));
    float cached_float = 0.0f;
    std::memcpy(&cached_float, &state.sampler_bias_bits_9ac[sampler], sizeof(cached_float));

    // Matches ucomiss + lahf + test ah, 0x44 + jnp: skip only on ordered equality.
    if (cached_float == target_float) {
        return;
    }

    // Stores the raw 32-bit value bits (movss from [ebp+0x10]) and forwards to SetSamplerState.
    state.sampler_bias_bits_9ac[sampler] = value_bits;
    if (hooks.set_sampler_state != nullptr) {
        hooks.set_sampler_state(state.device_78,
                                sampler,
                                kSamplerStateMipMapLodBias,
                                value_bits,
                                hooks.user_data);
    }
}

} // namespace rr::recovered::render
