#include "render.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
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

        if (hooks.create_effect_target != nullptr) {
            if (!hooks.create_effect_target(state, hooks.user_data)) {
                break;
            }
        } else if (state.render_targets != nullptr) {
            if (!create_effect_target(*state.render_targets, hooks.error_hooks)) {
                break;
            }
        }

        if (hooks.create_aux_target_a != nullptr) {
            if (!hooks.create_aux_target_a(state, hooks.user_data)) {
                break;
            }
        } else if (state.render_targets != nullptr) {
            if (!create_aux_target_a(*state.render_targets, hooks.error_hooks)) {
                break;
            }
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

// ---------------------------------------------------------------------------
// Consolidated Viewport, Display Modes, Effect/Aux-A Targets, Frame Interval,
// Screenshot Capture, Target Dimensions, and Error/Startup Messaging (12)
// ---------------------------------------------------------------------------

namespace {

inline void write_le16(std::uint8_t* p, std::uint16_t v) {
    p[0] = static_cast<std::uint8_t>(v & 0xffu);
    p[1] = static_cast<std::uint8_t>((v >> 8u) & 0xffu);
}

inline std::int32_t trunc_float_to_i32(float value) {
    // Matches x86 cvttss2si / __ftol2_sse: integer indefinite (0x80000000) on NaN or overflow.
    if (!std::isfinite(value) || value < -2147483648.0f || value >= 2147483648.0f) {
        return std::numeric_limits<std::int32_t>::min();
    }
    return static_cast<std::int32_t>(value);
}

inline std::uint32_t trunc_double_to_u32(double value) {
    // Matches MSVC __dtoui3 (0x8f9131) for finite non-negative in-range doubles;
    // returns 0x80000000u on non-finite or out-of-range inputs without C++ UB.
    if (!std::isfinite(value) || value < 0.0 || value >= 4294967296.0) {
        return 0x80000000u;
    }
    return static_cast<std::uint32_t>(value);
}

inline std::int32_t arith_shift_right(std::int32_t value, std::uint8_t shift) {
    if (shift == 0u) {
        return value;
    }
    const std::uint32_t bits = static_cast<std::uint32_t>(value);
    if (value >= 0) {
        return static_cast<std::int32_t>(bits >> shift);
    }
    const std::uint32_t sign_fill = ~0u << (32u - shift);
    return static_cast<std::int32_t>((bits >> shift) | sign_fill);
}

inline char16_t cp1252_byte_to_utf16(std::uint8_t byte) {
    if (byte < 0x80u || byte >= 0xa0u) {
        return static_cast<char16_t>(byte);
    }
    static constexpr char16_t kCp1252Upper80To9f[32] = {
        0x20acu, 0x0081u, 0x201au, 0x0192u, 0x201eu, 0x2026u, 0x2020u, 0x2021u,
        0x02c6u, 0x2030u, 0x0160u, 0x2039u, 0x0152u, 0x008du, 0x017du, 0x008fu,
        0x0090u, 0x2018u, 0x2019u, 0x201cu, 0x201du, 0x2022u, 0x2013u, 0x2014u,
        0x02dcu, 0x2122u, 0x0161u, 0x203au, 0x0153u, 0x009du, 0x017eu, 0x0178u,
    };
    return kCp1252Upper80To9f[byte - 0x80u];
}

inline std::int32_t default_cp1252_to_wide(const char* narrow_text,
                                           char16_t* wide_buf,
                                           std::int32_t cch_wide) {
    const std::size_t len_with_nul = std::strlen(narrow_text) + 1u;
    if (wide_buf == nullptr || cch_wide == 0) {
        return static_cast<std::int32_t>(len_with_nul);
    }
    if (cch_wide < static_cast<std::int32_t>(len_with_nul)) {
        return 0;
    }
    for (std::size_t i = 0; i < len_with_nul; ++i) {
        wide_buf[i] = cp1252_byte_to_utf16(static_cast<std::uint8_t>(narrow_text[i]));
    }
    return static_cast<std::int32_t>(len_with_nul);
}

} // namespace

float floor_float(float value) {
    const double widened = static_cast<double>(value);
    const double rounded = std::floor(widened);
    return static_cast<float>(rounded);
}

void fit_dimensions(std::uint32_t& width, std::uint32_t& height) {
    const float width_f = static_cast<float>(static_cast<double>(width));
    const float candidate_h_f =
        floor_float(width_f / kViewportFitAspectRatio + kViewportFitRoundingHalf);
    const std::int32_t candidate_h = trunc_float_to_i32(candidate_h_f);
    if (static_cast<std::uint32_t>(candidate_h) <= height) {
        height = static_cast<std::uint32_t>(candidate_h);
        return;
    }

    const float height_f = static_cast<float>(static_cast<double>(height));
    const float candidate_w_f =
        floor_float(height_f * kViewportFitAspectRatio + kViewportFitRoundingHalf);
    width = static_cast<std::uint32_t>(trunc_float_to_i32(candidate_w_f));
}

void set_viewport_size(ViewportSizeState& state,
                       std::uint32_t width,
                       std::uint32_t height,
                       WindowState* window_bfcc28,
                       const ViewportSizeHooks& hooks) {
    state.requested_width_48c = width;
    state.requested_height_490 = height;

    if (state.fit_aspect_4b8 == 0u) {
        state.viewport_x_49c = 0u;
        state.viewport_y_4a0 = 0u;
        state.viewport_width_494 = width;
        state.viewport_height_498 = height;
        state.scaled_height_294 = static_cast<std::int32_t>(height) / 10 - 2;
        return;
    }

    std::uint32_t fitted_w = width;
    std::uint32_t fitted_h = height;
    if (hooks.fit_dimensions_hook != nullptr) {
        hooks.fit_dimensions_hook(fitted_w, fitted_h, hooks.user_data);
    } else {
        fit_dimensions(fitted_w, fitted_h);
    }

    state.viewport_width_494 = fitted_w;
    state.viewport_height_498 = fitted_h;
    state.scaled_height_294 = static_cast<std::int32_t>(fitted_h) / 10 - 2;

    const std::uint32_t offset_x = static_cast<std::uint32_t>(width - fitted_w) >> 1u;
    const std::uint32_t offset_y = static_cast<std::uint32_t>(height - fitted_h) >> 1u;
    state.viewport_x_49c = offset_x;
    state.viewport_y_4a0 = offset_y;

    if (window_bfcc28 != nullptr) {
        // WindowState +0x14 (unknown_0c[2]) and +0x18 (unknown_0c[3]).
        window_bfcc28->unknown_0c[2] = offset_x;
        window_bfcc28->unknown_0c[3] = offset_y;
    }
}

bool enumerate_display_modes(DisplayModesState& state,
                             std::uint32_t adapter,
                             std::uint32_t device_type,
                             std::uint32_t windowed_format,
                             std::uint32_t fullscreen_format,
                             std::uint32_t depth_format,
                             const DisplayModesHooks& hooks) {
    state.multisample_mask_288 = 0u;
    if (state.d3d9_70 == nullptr || state.d3d9_70->vtable == nullptr) {
        return false;
    }

    const Direct3D9Vtable& vt = *state.d3d9_70->vtable;
    if (vt.check_device_multisample_type != nullptr) {
        for (std::uint32_t i = 0; i < kMultiSampleCount; ++i) {
            const std::uint32_t msaa_type = kMultiSampleMinSamples + i;
            if (vt.check_device_multisample_type(
                    state.d3d9_70, adapter, device_type, windowed_format, 1, msaa_type, nullptr) < 0) {
                continue;
            }
            if (vt.check_device_multisample_type(
                    state.d3d9_70, adapter, device_type, depth_format, 1, msaa_type, nullptr) < 0) {
                continue;
            }
            if (vt.check_device_multisample_type(
                    state.d3d9_70, adapter, device_type, fullscreen_format, 0, msaa_type, nullptr) < 0) {
                continue;
            }
            if (vt.check_device_multisample_type(
                    state.d3d9_70, adapter, device_type, depth_format, 0, msaa_type, nullptr) < 0) {
                continue;
            }
            state.multisample_mask_288 |= (1u << msaa_type);
        }
    }

    const std::uint32_t mode_count =
        (vt.get_adapter_mode_count != nullptr)
            ? vt.get_adapter_mode_count(state.d3d9_70, adapter, kFormatX8R8G8B8)
            : 0u;

    if (state.modes_27c.capacity() < mode_count) {
        if (mode_count > kDisplayModeMaxCount) {
            if (hooks.length_error != nullptr) {
                hooks.length_error("vector<T> too long", hooks.user_data);
            }
            return false;
        }
        state.modes_27c.reserve(mode_count);
    }

    if (vt.enum_adapter_modes != nullptr) {
        for (std::uint32_t idx = 0; idx < mode_count; ++idx) {
            D3dDisplayMode mode{};
            if (vt.enum_adapter_modes(state.d3d9_70, adapter, kFormatX8R8G8B8, idx, &mode) >= 0) {
                DisplayMode entry{};
                entry.width = mode.width;
                entry.height = mode.height;
                entry.other[0] = 0u;
                entry.other[1] = 0u;
                entry.other[2] = mode.refresh_rate;
                entry.other[3] = 0u;
                state.modes_27c.push_back(entry);
            }
        }
    }

    if (state.modes_27c.empty()) {
        state.error_54 = "Failed to find any suitable display modes!";
        return false;
    }
    return true;
}

bool create_effect_target(GraphicsRenderTargetsState& state,
                          const GraphicsErrorFormatHooks& hooks) {
    if (state.effect_enabled_4bc == 0u) {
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
        state.effect_format_1fc,
        0u,
        &state.effect_texture_434,
        nullptr);
    if (tex_hr < 0) {
        state.error_54 =
            std::string("Failed to create effect target texture. Error: ") +
            format_graphics_error_code(tex_hr, hooks);
        return false;
    }

    ComResource* const texture = state.effect_texture_434;
    if (texture == nullptr || texture->vtable == nullptr ||
        texture->vtable->get_surface_level == nullptr) {
        return false;
    }
    const std::int32_t surf_hr = texture->vtable->get_surface_level(
        texture, 0u, &state.effect_surface_438);
    if (surf_hr < 0) {
        state.error_54 =
            std::string("Failed to get effect target surface from texture. Error: ") +
            format_graphics_error_code(surf_hr, hooks);
        return false;
    }

    return true;
}

bool create_aux_target_a(GraphicsRenderTargetsState& state,
                         const GraphicsErrorFormatHooks& hooks) {
    if (state.aux_a_enabled_a5e == 0u) {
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
        &state.aux_a_texture_43c,
        nullptr);
    if (tex_hr < 0) {
        state.error_54 =
            std::string("Failed to create effect target texture. Error: ") +
            format_graphics_error_code(tex_hr, hooks);
        return false;
    }

    ComResource* const texture = state.aux_a_texture_43c;
    if (texture == nullptr || texture->vtable == nullptr ||
        texture->vtable->get_surface_level == nullptr) {
        return false;
    }
    const std::int32_t surf_hr = texture->vtable->get_surface_level(
        texture, 0u, &state.aux_a_surface_440);
    if (surf_hr < 0) {
        state.error_54 =
            std::string("Failed to get effect target surface from texture. Error: ") +
            format_graphics_error_code(surf_hr, hooks);
        return false;
    }

    return true;
}

void measure_graphics_frame_interval(GraphicsFrameIntervalState& state,
                                     const GraphicsFrameIntervalHooks& hooks) {
    if (state.d3d9_70 != nullptr && state.d3d9_70->vtable != nullptr &&
        state.d3d9_70->vtable->get_adapter_display_mode != nullptr) {
        D3dDisplayMode mode{};
        const std::int32_t hr = state.d3d9_70->vtable->get_adapter_display_mode(
            state.d3d9_70, state.adapter_6c, &mode);
        if (hr >= 0 && mode.refresh_rate != 0u) {
            const float rate_f = static_cast<float>(static_cast<double>(mode.refresh_rate));
            state.frame_interval_4b4 = kFrameIntervalMsPerSecond / rate_f;
            return;
        }
    }

    auto present_once = [&]() {
        if (state.device_78 != nullptr && state.device_78->vtable != nullptr &&
            state.device_78->vtable->present != nullptr) {
            state.device_78->vtable->present(
                state.device_78, nullptr, nullptr, nullptr, nullptr);
        }
    };

    for (std::size_t i = 0; i < kFrameIntervalWarmupPresents; ++i) {
        present_once();
    }

    std::int64_t start_qpc = 0;
    if (hooks.query_performance_counter != nullptr) {
        hooks.query_performance_counter(&start_qpc, hooks.user_data);
    }

    for (std::size_t i = 0; i < kFrameIntervalMeasuredPresents; ++i) {
        present_once();
    }

    std::int64_t end_qpc = 0;
    if (hooks.query_performance_counter != nullptr) {
        hooks.query_performance_counter(&end_qpc, hooks.user_data);
    }

    // Original subtracts low 32-bit words of LARGE_INTEGER ([ebp-0x28] - [ebp-0x20]).
    const std::uint32_t delta_lo = static_cast<std::uint32_t>(
        static_cast<std::uint64_t>(end_qpc) - static_cast<std::uint64_t>(start_qpc));
    const double scaled = static_cast<double>(delta_lo) / state.qpc_ticks_per_unit_c00b50;
    const std::uint32_t scaled_u32 = trunc_double_to_u32(scaled);
    const float scaled_f = static_cast<float>(static_cast<double>(scaled_u32));
    state.frame_interval_4b4 =
        (scaled_f / kFrameIntervalMsPerSecond) / kFrameIntervalSampleCount;
}

void write_screenshot_capture(DevicePendingTargets& targets,
                              std::uint32_t& capture_index_c0d440,
                              const ScreenshotCaptureHooks& hooks) {
    if (targets.bound == 0u) {
        return;
    }

    const std::uint32_t color_slot = (targets.mode != 0u) ? targets.color_index : 0u;
    targets.bound = 0u;
    targets.bound_mode = 0u;

    auto run_cleanup = [&]() {
        if (hooks.cleanup_pending != nullptr) {
            hooks.cleanup_pending(targets, hooks.user_data);
        } else {
            cleanup_pending_targets(targets);
        }
    };

    ComResource* const source_surface =
        (2u + color_slot < DevicePendingTargets::kResourceCount)
            ? targets.resources[2u + color_slot]
            : nullptr;
    ComResource* const readback_surface = targets.resources[5];

    if (targets.graphics == nullptr || targets.graphics->vtable == nullptr ||
        targets.graphics->vtable->get_render_target_data == nullptr) {
        run_cleanup();
        return;
    }
    if (targets.graphics->vtable->get_render_target_data(
            targets.graphics, source_surface, readback_surface) < 0) {
        run_cleanup();
        return;
    }

    if (readback_surface == nullptr || readback_surface->vtable == nullptr ||
        readback_surface->vtable->lock_rect == nullptr) {
        run_cleanup();
        return;
    }
    SurfaceLockedRect locked{};
    if (readback_surface->vtable->lock_rect(
            readback_surface, &locked, nullptr, kLockFlagReadOnly) < 0) {
        run_cleanup();
        return;
    }

    char filename[256]{};
    std::snprintf(filename,
                  sizeof(filename),
                  "capture_%d.bmp",
                  static_cast<std::int32_t>(capture_index_c0d440));

    void* file = nullptr;
    const std::int32_t open_err =
        (hooks.fopen_s != nullptr)
            ? hooks.fopen_s(&file, filename, "wb", hooks.user_data)
            : -1;
    if (open_err == 0) {
        const std::uint32_t width = targets.viewport.width;
        const std::uint32_t height = targets.viewport.height;
        const std::uint32_t row_bytes = width * 4u;
        const std::uint32_t file_size = row_bytes * height + kBmpPixelDataOffset;

        std::uint8_t file_header[kBmpFileHeaderSize]{};
        write_le16(file_header + 0x00u, kBmpSignature);
        write_le32(file_header + 0x02u, file_size);
        write_le16(file_header + 0x06u, 0u);
        write_le16(file_header + 0x08u, 0u);
        write_le32(file_header + 0x0au, kBmpPixelDataOffset);

        std::uint8_t info_header[kBmpInfoHeaderSize]{};
        write_le32(info_header + 0x00u, kBmpInfoHeaderSize);
        write_le32(info_header + 0x04u, width);
        write_le32(info_header + 0x08u, height);
        write_le16(info_header + 0x0cu, 1u);
        write_le16(info_header + 0x0eu, 32u);
        write_le32(info_header + 0x10u, 0u);
        write_le32(info_header + 0x14u, 0u);
        write_le32(info_header + 0x18u, kBmpPixelsPerMeter96Dpi);
        write_le32(info_header + 0x1cu, kBmpPixelsPerMeter96Dpi);
        write_le32(info_header + 0x20u, 0u);
        write_le32(info_header + 0x24u, 0u);

        if (hooks.fwrite != nullptr) {
            hooks.fwrite(file_header, 1u, kBmpFileHeaderSize, file, hooks.user_data);
            hooks.fwrite(info_header, 1u, kBmpInfoHeaderSize, file, hooks.user_data);
        }

        if (height != 0u && locked.bits != nullptr) {
            auto* const bits_base = static_cast<std::uint8_t*>(locked.bits);
            for (std::uint32_t row_idx = height; row_idx > 0u; --row_idx) {
                std::uint8_t* const row =
                    bits_base + static_cast<std::ptrdiff_t>(locked.pitch) *
                                    static_cast<std::ptrdiff_t>(row_idx - 1u);
                for (std::uint32_t x = 0u; x < width; ++x) {
                    const std::size_t off = static_cast<std::size_t>(x) * 4u;
                    write_le32(row + off, read_le32(row + off) | kBmpOpaqueAlphaMask);
                }
                if (hooks.fwrite != nullptr) {
                    hooks.fwrite(row, 1u, row_bytes, file, hooks.user_data);
                }
            }
        }

        if (hooks.fflush != nullptr) {
            hooks.fflush(file, hooks.user_data);
        }
        if (hooks.fclose != nullptr) {
            hooks.fclose(file, hooks.user_data);
        }
        ++capture_index_c0d440;
    }

    if (readback_surface->vtable->unlock_rect != nullptr) {
        readback_surface->vtable->unlock_rect(readback_surface);
    }
    run_cleanup();
}

void initialize_render_target_dimensions(RenderTargetDimensions& dims,
                                         std::int32_t base_width,
                                         std::int32_t base_height) {
    // Derived from switch jump table 0x53d39c and 17-byte index table 0x53d3ac.
    static constexpr std::uint8_t kShiftForSlot[19] = {
        0u, 0u, 1u, 0u, 0u, 0u, 0u, 0u, 0u, 2u, 1u, 1u, 0u, 1u, 2u, 3u, 0u, 1u, 2u,
    };

    dims.base_width = base_width;
    dims.base_height = base_height;

    for (std::size_t i = 0; i < RenderTargetDimensions::kSlotCount; ++i) {
        if (i == 19u || i == 20u) {
            dims.widths[i] = RenderTargetDimensions::kFixedThumbnailWidth;
            dims.heights[i] = RenderTargetDimensions::kFixedThumbnailHeight;
        } else if (i == 21u || i == 22u) {
            dims.widths[i] = base_width / 2;
            dims.heights[i] = base_height / 2;
        } else {
            const std::uint8_t shift = kShiftForSlot[i];
            dims.widths[i] = arith_shift_right(base_width, shift);
            dims.heights[i] = arith_shift_right(base_height, shift);
        }
    }
}

std::string format_graphics_error_message(std::uint32_t error_code,
                                          const GraphicsErrorMessageHooks& hooks) {
    char* buffer = nullptr;
    if (hooks.format_message != nullptr) {
        hooks.format_message(kFormatMessageSystemFlags,
                             nullptr,
                             error_code,
                             0u,
                             &buffer,
                             0u,
                             nullptr,
                             hooks.user_data);
    }

    if (buffer != nullptr) {
        std::string result(buffer);
        if (hooks.local_free != nullptr) {
            hooks.local_free(buffer, hooks.user_data);
        }
        return result;
    }

    char fallback[128]{};
    std::snprintf(fallback,
                  sizeof(fallback),
                  "Unknown error 0x%08x (%d)",
                  error_code,
                  static_cast<std::int32_t>(error_code));
    return std::string(fallback);
}

std::u16string construct_cp1252_wide_string(const char* narrow_text,
                                            const Cp1252WideHooks& hooks) {
    if (narrow_text == nullptr) {
        return {};
    }

    const std::int32_t required =
        (hooks.multi_byte_to_wide_char != nullptr)
            ? hooks.multi_byte_to_wide_char(
                  kCodePageWindows1252, 0u, narrow_text, -1, nullptr, 0, hooks.user_data)
            : default_cp1252_to_wide(narrow_text, nullptr, 0);
    if (required <= 0) {
        return {};
    }

    const std::uint32_t count_u32 = static_cast<std::uint32_t>(required);
    const std::uint32_t alloc_bytes =
        (count_u32 > 0x7fffffffu) ? 0xffffffffu : (count_u32 * 2u);

    if (hooks.allocate_array != nullptr) {
        char16_t* const buffer = hooks.allocate_array(alloc_bytes, hooks.user_data);
        if (buffer == nullptr) {
            return {};
        }

        if (hooks.multi_byte_to_wide_char != nullptr) {
            hooks.multi_byte_to_wide_char(
                kCodePageWindows1252, 0u, narrow_text, -1, buffer, required, hooks.user_data);
        } else {
            default_cp1252_to_wide(narrow_text, buffer, required);
        }

        std::size_t len = 0u;
        while (len < static_cast<std::size_t>(count_u32) && buffer[len] != u'\0') {
            ++len;
        }
        std::u16string result(buffer, len);
        if (hooks.delete_array != nullptr) {
            hooks.delete_array(buffer, hooks.user_data);
        }
        return result;
    }

    std::vector<char16_t> buffer(static_cast<std::size_t>(count_u32), u'\0');
    if (hooks.multi_byte_to_wide_char != nullptr) {
        hooks.multi_byte_to_wide_char(
            kCodePageWindows1252, 0u, narrow_text, -1, buffer.data(), required, hooks.user_data);
    } else {
        default_cp1252_to_wide(narrow_text, buffer.data(), required);
    }

    std::size_t len = 0u;
    while (len < buffer.size() && buffer[len] != u'\0') {
        ++len;
    }
    return std::u16string(buffer.data(), len);
}

void show_graphics_startup_wide_message(const std::string& narrow_message,
                                        const GraphicsStartupMessageHooks& hooks) {
    const std::u16string wide_message =
        construct_cp1252_wide_string(narrow_message.c_str(), hooks.cp1252_hooks);

    const char16_t* raw_title = nullptr;
    if (hooks.get_service != nullptr) {
        StartupMessageService* const service = hooks.get_service(hooks.user_data);
        if (service != nullptr && service->vtable != nullptr &&
            service->vtable->get_wide_string != nullptr) {
            raw_title = service->vtable->get_wide_string(service, kStartupMessageTitleId);
        }
    }
    const std::u16string wide_title =
        (raw_title != nullptr) ? std::u16string(raw_title) : std::u16string();

    if (hooks.message_box_w != nullptr) {
        hooks.message_box_w(
            0u, wide_message.c_str(), wide_title.c_str(), kMessageBoxIconError, hooks.user_data);
    }
}

// ---------------------------------------------------------------------------
// Consolidated Graphics Startup, Manager Lock, Capabilities, Device Creation,
// Vertex Declarations, Shader Pair Creation, and Model Viewer Overlay (7)
// ---------------------------------------------------------------------------

namespace {

inline constexpr VertexElement9 kDeclEnd{0xffu, 0u, 17u, 0u, 0u, 0u};

inline constexpr VertexElement9 kVertexDecl0[] = {
    {0u, 0u, 2u, 0u, 0u, 0u},
    kDeclEnd,
};
inline constexpr VertexElement9 kVertexDecl1[] = {
    {0u, 0u, 2u, 0u, 0u, 0u},
    {0u, 12u, 2u, 0u, 3u, 0u},
    kDeclEnd,
};
inline constexpr VertexElement9 kVertexDecl2[] = {
    {0u, 0u, 2u, 0u, 0u, 0u},
    {0u, 12u, 2u, 0u, 3u, 0u},
    {0u, 24u, 1u, 0u, 5u, 0u},
    kDeclEnd,
};
inline constexpr VertexElement9 kVertexDecl3[] = {
    {0u, 0u, 2u, 0u, 0u, 0u},
    {0u, 12u, 2u, 0u, 3u, 0u},
    {0u, 24u, 1u, 0u, 5u, 0u},
    {0u, 32u, 1u, 0u, 5u, 1u},
    kDeclEnd,
};
inline constexpr VertexElement9 kVertexDecl4[] = {
    {0u, 0u, 2u, 0u, 0u, 0u},
    {0u, 12u, 4u, 0u, 10u, 0u},
    kDeclEnd,
};
inline constexpr VertexElement9 kVertexDecl5[] = {
    {0u, 0u, 2u, 0u, 0u, 0u},
    {0u, 12u, 1u, 0u, 5u, 0u},
    {0u, 20u, 4u, 0u, 10u, 0u},
    kDeclEnd,
};
inline constexpr VertexElement9 kVertexDecl6[] = {
    {0u, 0u, 2u, 0u, 0u, 0u},
    {0u, 12u, 1u, 0u, 5u, 0u},
    {0u, 20u, 1u, 0u, 5u, 1u},
    {0u, 28u, 4u, 0u, 10u, 0u},
    kDeclEnd,
};
inline constexpr VertexElement9 kVertexDecl7[] = {
    {0u, 0u, 2u, 0u, 0u, 0u},
    {0u, 12u, 2u, 0u, 3u, 0u},
    {0u, 24u, 1u, 0u, 5u, 0u},
    {0u, 32u, 4u, 0u, 10u, 0u},
    kDeclEnd,
};
inline constexpr VertexElement9 kVertexDecl8[] = {
    {0u, 0u, 2u, 0u, 0u, 0u},
    {0u, 12u, 2u, 0u, 3u, 0u},
    {0u, 24u, 1u, 0u, 5u, 0u},
    {0u, 32u, 1u, 0u, 5u, 1u},
    {0u, 40u, 4u, 0u, 10u, 0u},
    kDeclEnd,
};
inline constexpr VertexElement9 kVertexDecl9[] = {
    {0u, 0u, 2u, 0u, 0u, 0u},
    {0u, 12u, 1u, 0u, 5u, 0u},
    {0u, 20u, 4u, 0u, 10u, 0u},
    {0u, 24u, 3u, 0u, 6u, 0u},
    kDeclEnd,
};
inline constexpr VertexElement9 kVertexDecl10[] = {
    {0u, 0u, 2u, 0u, 0u, 0u},
    {0u, 12u, 1u, 0u, 5u, 0u},
    {0u, 20u, 4u, 0u, 10u, 0u},
    {0u, 24u, 0u, 0u, 1u, 0u},
    kDeclEnd,
};
inline constexpr VertexElement9 kVertexDecl11[] = {
    {0u, 0u, 2u, 0u, 0u, 0u},
    {0u, 12u, 16u, 0u, 3u, 0u},
    kDeclEnd,
};
inline constexpr VertexElement9 kVertexDecl12[] = {
    {0u, 0u, 2u, 0u, 0u, 0u},
    {0u, 12u, 16u, 0u, 3u, 0u},
    {0u, 20u, 15u, 0u, 5u, 0u},
    kDeclEnd,
};
inline constexpr VertexElement9 kVertexDecl13[] = {
    {0u, 0u, 2u, 0u, 0u, 0u},
    {0u, 12u, 16u, 0u, 3u, 0u},
    {0u, 20u, 15u, 0u, 5u, 0u},
    {0u, 24u, 15u, 0u, 5u, 1u},
    kDeclEnd,
};
inline constexpr VertexElement9 kVertexDecl14[] = {
    {0u, 0u, 2u, 0u, 0u, 0u},
    {0u, 12u, 15u, 0u, 5u, 0u},
    {0u, 16u, 4u, 0u, 10u, 0u},
    kDeclEnd,
};
inline constexpr VertexElement9 kVertexDecl15[] = {
    {0u, 0u, 2u, 0u, 0u, 0u},
    {0u, 12u, 15u, 0u, 5u, 0u},
    {0u, 16u, 15u, 0u, 5u, 1u},
    {0u, 20u, 4u, 0u, 10u, 0u},
    kDeclEnd,
};
inline constexpr VertexElement9 kVertexDecl16[] = {
    {0u, 0u, 2u, 0u, 0u, 0u},
    {0u, 12u, 16u, 0u, 3u, 0u},
    {0u, 20u, 15u, 0u, 5u, 0u},
    {0u, 24u, 4u, 0u, 10u, 0u},
    kDeclEnd,
};
inline constexpr VertexElement9 kVertexDecl17[] = {
    {0u, 0u, 2u, 0u, 0u, 0u},
    {0u, 12u, 16u, 0u, 3u, 0u},
    {0u, 20u, 15u, 0u, 5u, 0u},
    {0u, 24u, 15u, 0u, 5u, 1u},
    {0u, 28u, 4u, 0u, 10u, 0u},
    kDeclEnd,
};
inline constexpr VertexElement9 kVertexDecl18[] = {
    {0u, 0u, 2u, 0u, 0u, 0u},
    {0u, 12u, 16u, 0u, 3u, 0u},
    {0u, 20u, 15u, 0u, 5u, 0u},
    {0u, 24u, 16u, 0u, 6u, 0u},
    kDeclEnd,
};
inline constexpr VertexElement9 kVertexDecl19[] = {
    {0u, 0u, 2u, 0u, 0u, 0u},
    {0u, 12u, 16u, 0u, 3u, 0u},
    {0u, 20u, 15u, 0u, 5u, 0u},
    {0u, 24u, 4u, 0u, 10u, 0u},
    {0u, 28u, 16u, 0u, 6u, 0u},
    kDeclEnd,
};
inline constexpr VertexElement9 kVertexDecl20[] = {
    {0u, 0u, 2u, 0u, 0u, 0u},
    {0u, 12u, 16u, 0u, 3u, 0u},
    {0u, 20u, 15u, 0u, 5u, 0u},
    {0u, 24u, 15u, 0u, 5u, 1u},
    {0u, 28u, 4u, 0u, 10u, 0u},
    {0u, 32u, 16u, 0u, 6u, 0u},
    kDeclEnd,
};
inline constexpr VertexElement9 kVertexDecl21[] = {
    {0u, 0u, 2u, 0u, 0u, 0u},
    {0u, 12u, 16u, 0u, 3u, 0u},
    {0u, 20u, 15u, 0u, 5u, 0u},
    {0u, 24u, 15u, 0u, 5u, 1u},
    {0u, 28u, 16u, 0u, 6u, 0u},
    kDeclEnd,
};
inline constexpr VertexElement9 kVertexDecl22[] = {
    {0u, 0u, 2u, 0u, 0u, 0u},
    {0u, 12u, 16u, 0u, 3u, 0u},
    {0u, 20u, 15u, 0u, 5u, 0u},
    {0u, 24u, 5u, 0u, 2u, 0u},
    {0u, 28u, 16u, 0u, 1u, 0u},
    kDeclEnd,
};
inline constexpr VertexElement9 kVertexDecl23[] = {
    {0u, 0u, 2u, 0u, 0u, 0u},
    {0u, 12u, 16u, 0u, 3u, 0u},
    {0u, 20u, 15u, 0u, 5u, 0u},
    {0u, 24u, 15u, 0u, 5u, 1u},
    {0u, 28u, 5u, 0u, 2u, 0u},
    {0u, 32u, 16u, 0u, 1u, 0u},
    kDeclEnd,
};
inline constexpr VertexElement9 kVertexDecl24[] = {
    {0u, 0u, 2u, 0u, 0u, 0u},
    {0u, 12u, 16u, 0u, 3u, 0u},
    {0u, 20u, 15u, 0u, 5u, 0u},
    {0u, 24u, 16u, 0u, 6u, 0u},
    {0u, 32u, 5u, 0u, 2u, 0u},
    {0u, 36u, 16u, 0u, 1u, 0u},
    kDeclEnd,
};
inline constexpr VertexElement9 kVertexDecl25[] = {
    {0u, 0u, 2u, 0u, 0u, 0u},
    {0u, 12u, 16u, 0u, 3u, 0u},
    {0u, 20u, 15u, 0u, 5u, 0u},
    {0u, 24u, 15u, 0u, 5u, 1u},
    {0u, 28u, 15u, 0u, 5u, 2u},
    {0u, 32u, 4u, 0u, 10u, 0u},
    {0u, 36u, 16u, 0u, 6u, 0u},
    kDeclEnd,
};
inline constexpr VertexElement9 kVertexDecl26[] = {
    {0u, 0u, 2u, 0u, 0u, 0u},
    {0u, 12u, 16u, 0u, 3u, 0u},
    {0u, 20u, 15u, 0u, 5u, 0u},
    {0u, 24u, 15u, 0u, 5u, 1u},
    {0u, 28u, 16u, 0u, 6u, 0u},
    {0u, 36u, 5u, 0u, 2u, 0u},
    {0u, 40u, 16u, 0u, 1u, 0u},
    kDeclEnd,
};
inline constexpr VertexElement9 kVertexDecl27[] = {
    {0u, 0u, 2u, 0u, 0u, 0u},
    {0u, 12u, 16u, 0u, 3u, 0u},
    {0u, 20u, 15u, 0u, 5u, 0u},
    {0u, 24u, 4u, 0u, 10u, 0u},
    {0u, 28u, 5u, 0u, 2u, 0u},
    {0u, 32u, 16u, 0u, 1u, 0u},
    kDeclEnd,
};
inline constexpr VertexElement9 kVertexDecl28[] = {
    {0u, 0u, 2u, 0u, 0u, 0u},
    {0u, 12u, 16u, 0u, 3u, 0u},
    {0u, 20u, 15u, 0u, 5u, 0u},
    {0u, 24u, 4u, 0u, 10u, 0u},
    {0u, 28u, 16u, 0u, 6u, 0u},
    {0u, 36u, 5u, 0u, 2u, 0u},
    {0u, 40u, 16u, 0u, 1u, 0u},
    kDeclEnd,
};
inline constexpr VertexElement9 kVertexDecl29[] = {
    {0u, 0u, 2u, 0u, 0u, 0u},
    {0u, 12u, 16u, 0u, 3u, 0u},
    {0u, 20u, 15u, 0u, 5u, 0u},
    {0u, 24u, 15u, 0u, 5u, 1u},
    {0u, 28u, 15u, 0u, 5u, 2u},
    {0u, 32u, 4u, 0u, 10u, 0u},
    kDeclEnd,
};
inline constexpr VertexElement9 kVertexDecl30[] = {
    {0u, 0u, 2u, 0u, 0u, 0u},
    {0u, 12u, 16u, 0u, 3u, 0u},
    {0u, 20u, 15u, 0u, 5u, 0u},
    {0u, 24u, 15u, 0u, 5u, 1u},
    {0u, 28u, 15u, 0u, 5u, 2u},
    {0u, 32u, 15u, 0u, 5u, 3u},
    {0u, 36u, 4u, 0u, 10u, 0u},
    kDeclEnd,
};
inline constexpr VertexElement9 kVertexDecl31[] = {
    {0u, 0u, 2u, 0u, 0u, 0u},
    {0u, 12u, 16u, 0u, 3u, 0u},
    {0u, 20u, 15u, 0u, 5u, 0u},
    {0u, 24u, 15u, 0u, 5u, 1u},
    {0u, 28u, 16u, 0u, 6u, 0u},
    {0u, 36u, 2u, 0u, 0u, 1u},
    {0u, 48u, 2u, 0u, 0u, 2u},
    kDeclEnd,
};
inline constexpr VertexElement9 kVertexDecl32[] = {
    {0u, 0u, 2u, 0u, 0u, 0u},
    {0u, 12u, 16u, 0u, 3u, 0u},
    {0u, 20u, 15u, 0u, 5u, 0u},
    {0u, 24u, 2u, 0u, 0u, 1u},
    {0u, 36u, 2u, 0u, 0u, 2u},
    kDeclEnd,
};

inline constexpr const VertexElement9* kVertexDeclTable[kVertexDeclarationCount] = {
    kVertexDecl0,  kVertexDecl1,  kVertexDecl2,  kVertexDecl3,  kVertexDecl4,
    kVertexDecl5,  kVertexDecl6,  kVertexDecl7,  kVertexDecl8,  kVertexDecl9,
    kVertexDecl10, kVertexDecl11, kVertexDecl12, kVertexDecl13, kVertexDecl14,
    kVertexDecl15, kVertexDecl16, kVertexDecl17, kVertexDecl18, kVertexDecl19,
    kVertexDecl20, kVertexDecl21, kVertexDecl22, kVertexDecl23, kVertexDecl24,
    kVertexDecl25, kVertexDecl26, kVertexDecl27, kVertexDecl28, kVertexDecl29,
    kVertexDecl30, kVertexDecl31, kVertexDecl32,
};

inline constexpr std::uint32_t kVertexStrideTable[kVertexDeclarationCount] = {
    0x0cu, 0x18u, 0x20u, 0x28u, 0x10u, 0x18u, 0x20u, 0x24u, 0x2cu, 0x28u, 0x1cu,
    0x14u, 0x18u, 0x1cu, 0x14u, 0x18u, 0x1cu, 0x20u, 0x20u, 0x24u, 0x28u, 0x24u,
    0x24u, 0x28u, 0x2cu, 0x2cu, 0x30u, 0x28u, 0x30u, 0x24u, 0x28u, 0x3cu, 0x30u,
};

void release_d3d9_and_clear(GraphicsCapabilitiesState& state,
                            const GraphicsCapabilitiesHooks& hooks) {
    if (state.d3d9_70 != nullptr) {
        if (hooks.release_d3d9 != nullptr) {
            hooks.release_d3d9(state.d3d9_70, hooks.user_data);
        }
        state.d3d9_70 = nullptr;
    }
}

bool check_texture_format_pair(const GraphicsCapabilitiesState& state,
                               std::uint32_t backbuffer_fmt,
                               std::uint32_t candidate,
                               const GraphicsCapabilitiesHooks& hooks) {
    if (hooks.check_device_format == nullptr) {
        return false;
    }
    const std::uint32_t adapter_fmt = state.adapter_mode_26c.format;
    if (hooks.check_device_format(state.d3d9_70,
                                  state.adapter_6c,
                                  state.device_type_1b0,
                                  adapter_fmt,
                                  kD3dUsageRenderTarget,
                                  kD3dRtypeTexture,
                                  candidate,
                                  hooks.user_data) < 0) {
        return false;
    }
    if (adapter_fmt == backbuffer_fmt) {
        return true;
    }
    return hooks.check_device_format(state.d3d9_70,
                                     state.adapter_6c,
                                     state.device_type_1b0,
                                     backbuffer_fmt,
                                     kD3dUsageRenderTarget,
                                     kD3dRtypeTexture,
                                     candidate,
                                     hooks.user_data) >= 0;
}

void dispatch_startup_message(const std::string& message,
                              const GraphicsStartupHooks& hooks) {
    if (hooks.show_startup_message != nullptr) {
        hooks.show_startup_message(message, hooks.user_data);
    } else {
        show_graphics_startup_wide_message(message, hooks.message_hooks);
    }
}

void emit_overlay_line(ModelViewerOverlayDebugOutput* debug_out,
                       std::int32_t x,
                       std::int32_t y,
                       std::int32_t colour,
                       const char* text,
                       const char* raw_fmt) {
    if (debug_out != nullptr && debug_out->print_line != nullptr) {
        debug_out->print_line(debug_out, x, y, colour, text, raw_fmt, debug_out->user_data);
    }
}

} // namespace

GraphicsManagerState* initialize_graphics_manager_lock(
    GraphicsManagerState& manager,
    const GraphicsManagerLockInitHooks& hooks) {
    manager.flag_04 = 0u;
    manager.vtable = kGraphicsManagerVtable;
    manager.dims.base_width = 0;
    manager.dims.base_height = 0;
    manager.word_10 = 0u;
    manager.field_14 = 0u;
    manager.field_18 = 0u;
    manager.fields_18c[0] = 0u;
    manager.records_1c0 = {};
    manager.ptrs_1fc = {};

    if (hooks.initialize_critical_section_and_spin_count != nullptr) {
        hooks.initialize_critical_section_and_spin_count(
            manager.lock_208, kGraphicsLockSpinCount, hooks.user_data);
    }

    manager.ptrs_220 = {};
    manager.ptrs_22c = {};
    for (std::uint32_t& word : manager.extra_238) {
        word = 0u;
    }
    manager.field_25c = 0u;
    manager.field_260 = 0xffffffffu;

    auto ensure_u32_capacity = [&](GraphicsManagerPointerVector& vec) {
        const std::uint32_t current =
            static_cast<std::uint32_t>(vec.capacity_end - vec.begin);
        if (current < kGraphicsManagerPointerReserveCount &&
            hooks.reserve_u32_vector != nullptr) {
            hooks.reserve_u32_vector(vec, kGraphicsManagerPointerReserveCount, hooks.user_data);
        }
    };
    ensure_u32_capacity(manager.ptrs_1fc);
    ensure_u32_capacity(manager.ptrs_220);
    ensure_u32_capacity(manager.ptrs_22c);

    for (std::size_t i = 0; i < RenderTargetDimensions::kSlotCount; ++i) {
        manager.dims.widths[i] = 0;
        manager.dims.heights[i] = 0;
        manager.slots_d4[i] = 0u;
        manager.slots_130[i] = 0u;
    }

    const std::uint32_t record16_cap = static_cast<std::uint32_t>(
        (manager.records_1c0.capacity_end - manager.records_1c0.begin) /
        static_cast<std::ptrdiff_t>(kGraphicsSlot16Stride));
    if (record16_cap < kGraphicsManagerRecord16ReserveCount &&
        hooks.reserve_slot16_vector != nullptr) {
        hooks.reserve_slot16_vector(
            manager.records_1c0, kGraphicsManagerRecord16ReserveCount, hooks.user_data);
    }

    for (std::uint32_t& s : manager.sentinel_1cc) {
        s = 0xffffffffu;
    }
    for (std::uint32_t& f : manager.fields_18c) {
        f = 0u;
    }
    manager.flag_1bc = 0u;

    return &manager;
}

bool create_shader_pair(ShaderRecord& record,
                        GraphicsDevice* device,
                        const void* vertex_bytecode,
                        const void* pixel_bytecode,
                        const ShaderPairCreateHooks& hooks) {
    if (hooks.create_vertex_shader == nullptr ||
        hooks.create_vertex_shader(device, vertex_bytecode, &record.vertex_shader, hooks.user_data) < 0) {
        return false;
    }

    if (hooks.get_shader_constant_table == nullptr ||
        hooks.get_shader_constant_table(vertex_bytecode, &record.vertex_constants, hooks.user_data) < 0) {
        release_com(record.vertex_shader);
        record.vertex_shader = nullptr;
        return false;
    }

    if (hooks.create_pixel_shader == nullptr ||
        hooks.create_pixel_shader(device, pixel_bytecode, &record.pixel_shader, hooks.user_data) < 0) {
        release_com(record.vertex_constants);
        record.vertex_constants = nullptr;
        release_com(record.vertex_shader);
        record.vertex_shader = nullptr;
        return false;
    }

    if (hooks.get_shader_constant_table(pixel_bytecode, &record.pixel_constants, hooks.user_data) < 0) {
        release_com(record.pixel_shader);
        record.pixel_shader = nullptr;
        release_com(record.vertex_constants);
        record.vertex_constants = nullptr;
        release_com(record.vertex_shader);
        record.vertex_shader = nullptr;
        return false;
    }

    return true;
}

bool probe_graphics_capabilities(GraphicsCapabilitiesState& state,
                                 const GraphicsCapabilitiesHooks& hooks) {
    if (hooks.get_module_handle_a != nullptr) {
        hooks.get_module_handle_a("d3d9.dll", hooks.user_data);
    }

    if (state.d3d9_70 == nullptr && hooks.direct3d_create9 != nullptr) {
        state.d3d9_70 = hooks.direct3d_create9(kD3dSdkVersion, hooks.user_data);
    }
    if (state.d3d9_70 == nullptr) {
        const std::uint32_t last_error =
            (hooks.get_last_error != nullptr) ? hooks.get_last_error(hooks.user_data) : 0u;
        state.error_54 =
            "Direct3DCreate9() failed. Error: " +
            format_graphics_error_message(last_error, hooks.error_message_hooks);
        return false;
    }

    state.adapter_6c = 0u;
    state.device_type_1b0 = kD3dDevTypeHal;

    std::int32_t mode_hr = -1;
    if (state.d3d9_70->vtable != nullptr &&
        state.d3d9_70->vtable->get_adapter_display_mode != nullptr) {
        mode_hr = state.d3d9_70->vtable->get_adapter_display_mode(
            state.d3d9_70, 0u, &state.adapter_mode_26c);
    }
    if (mode_hr < 0) {
        state.error_54 =
            "GetAdapterDisplayMode() failed. Error: " +
            format_graphics_error_code(mode_hr, hooks.error_format_hooks);
        release_d3d9_and_clear(state, hooks);
        return false;
    }

    const std::uint32_t adapter_fmt = state.adapter_mode_26c.format;
    const std::uint32_t display_candidates_32[4] = {
        adapter_fmt, kFormatX8R8G8B8, kFormatR5G6B5, kFormatX1R5G5B5,
    };
    const std::uint32_t display_candidates_16[3] = {
        kFormatR5G6B5, kFormatX1R5G5B5, adapter_fmt,
    };
    const std::uint32_t* const display_candidates =
        (state.prefer_16bit_4be != 0u) ? display_candidates_16 : display_candidates_32;
    const std::size_t display_count = (state.prefer_16bit_4be != 0u) ? 3u : 4u;

    std::uint32_t backbuffer_fmt = 0u;
    for (std::size_t i = 0; i < display_count; ++i) {
        if (hooks.check_device_format != nullptr &&
            hooks.check_device_format(state.d3d9_70,
                                      state.adapter_6c,
                                      state.device_type_1b0,
                                      adapter_fmt,
                                      kD3dUsageRenderTarget,
                                      kD3dRtypeSurface,
                                      display_candidates[i],
                                      hooks.user_data) >= 0) {
            backbuffer_fmt = display_candidates[i];
            break;
        }
    }
    if (backbuffer_fmt == 0u) {
        state.error_54 = "Unable to choose a display format!";
        release_d3d9_and_clear(state, hooks);
        return false;
    }

    static constexpr std::uint32_t kIntensityCandidates[5] = {
        kFormatL8, kFormatA8, kFormatL16, kFormatR16F, kFormatA8R8G8B8,
    };
    for (const std::uint32_t cand : kIntensityCandidates) {
        if (check_texture_format_pair(state, backbuffer_fmt, cand, hooks)) {
            state.intensity_format_1f0 = cand;
            break;
        }
    }
    if (state.intensity_format_1f0 == 0u) {
        state.error_54 = "Unable to choose a suitable intensity format!";
        release_d3d9_and_clear(state, hooks);
        return false;
    }

    static constexpr std::uint32_t kIntensityAlphaCandidates[3] = {
        kFormatA8L8, kFormatG16R16, kFormatA4L4,
    };
    for (const std::uint32_t cand : kIntensityAlphaCandidates) {
        if (check_texture_format_pair(state, backbuffer_fmt, cand, hooks)) {
            state.intensity_alpha_format_1f4 = cand;
            break;
        }
    }
    if (state.intensity_alpha_format_1f4 == 0u) {
        state.error_54 = "Unable to choose a suitable intensity+alpha format!";
        release_d3d9_and_clear(state, hooks);
        return false;
    }

    static constexpr std::uint32_t kArgbCandidates[5] = {
        kFormatA8R8G8B8,
        kFormatA16B16G16R16,
        kFormatA4R4G4B4,
        kFormatA2B10G10R10,
        kFormatA2R10G10B10,
    };
    for (const std::uint32_t cand : kArgbCandidates) {
        if (check_texture_format_pair(state, backbuffer_fmt, cand, hooks)) {
            state.colour_format_1f8 = cand;
            break;
        }
    }
    if (state.colour_format_1f8 == 0u) {
        state.error_54 = "Unable to choose a suitable ARGB format!";
        release_d3d9_and_clear(state, hooks);
        return false;
    }

    const std::int32_t caps_hr =
        (hooks.get_device_caps != nullptr)
            ? hooks.get_device_caps(
                  state.d3d9_70, state.adapter_6c, state.device_type_1b0, state, hooks.user_data)
            : -1;
    if (caps_hr < 0) {
        state.error_54 =
            "GetDeviceCaps() failed. Error: " +
            format_graphics_error_code(caps_hr, hooks.error_format_hooks);
        release_d3d9_and_clear(state, hooks);
        return false;
    }

    if (state.max_anisotropy_9a4 > state.max_anisotropy_ec) {
        state.max_anisotropy_9a4 = state.max_anisotropy_ec;
    }

    std::uint8_t force_sw_vertex = 0u;
    bool min_caps_ok = false;
    if (hooks.check_minimum_caps_hook != nullptr) {
        min_caps_ok = hooks.check_minimum_caps_hook(state, &force_sw_vertex, hooks.user_data);
    } else {
        min_caps_ok =
            check_minimum_caps(state.caps_state, &force_sw_vertex, hooks.minimum_caps_hooks);
        if (!min_caps_ok) {
            state.error_54 = state.caps_state.diagnostic;
        }
    }
    if (!min_caps_ok) {
        release_d3d9_and_clear(state, hooks);
        return false;
    }

    static constexpr std::uint32_t kDepthCandidates32[6] = {
        kFormatD24S8, kFormatD24X4S4, kFormatD15S1, kFormatD32, kFormatD24X8, kFormatD16,
    };
    static constexpr std::uint32_t kDepthCandidates16[6] = {
        kFormatD16, kFormatD15S1, kFormatD24S8, kFormatD24X4S4, kFormatD24X8, kFormatD32,
    };
    const std::uint32_t* const depth_candidates =
        (state.prefer_16bit_4be != 0u) ? kDepthCandidates16 : kDepthCandidates32;

    std::uint32_t depth_fmt = 0u;
    for (std::size_t i = 0; i < 6u; ++i) {
        const std::uint32_t cand = depth_candidates[i];
        if (hooks.check_device_format == nullptr || hooks.check_depth_stencil_match == nullptr) {
            break;
        }
        if (hooks.check_device_format(state.d3d9_70,
                                      state.adapter_6c,
                                      state.device_type_1b0,
                                      adapter_fmt,
                                      kD3dUsageDepthStencil,
                                      kD3dRtypeSurface,
                                      cand,
                                      hooks.user_data) < 0) {
            continue;
        }
        if (adapter_fmt != backbuffer_fmt &&
            hooks.check_device_format(state.d3d9_70,
                                      state.adapter_6c,
                                      state.device_type_1b0,
                                      backbuffer_fmt,
                                      kD3dUsageDepthStencil,
                                      kD3dRtypeSurface,
                                      cand,
                                      hooks.user_data) < 0) {
            continue;
        }
        if (hooks.check_depth_stencil_match(state.d3d9_70,
                                            state.adapter_6c,
                                            state.device_type_1b0,
                                            adapter_fmt,
                                            backbuffer_fmt,
                                            cand,
                                            hooks.user_data) < 0) {
            continue;
        }
        if (adapter_fmt != backbuffer_fmt &&
            hooks.check_depth_stencil_match(state.d3d9_70,
                                            state.adapter_6c,
                                            state.device_type_1b0,
                                            backbuffer_fmt,
                                            backbuffer_fmt,
                                            cand,
                                            hooks.user_data) < 0) {
            continue;
        }
        depth_fmt = cand;
        break;
    }
    if (depth_fmt == 0u) {
        state.error_54 = "Could not find an appropriate depth buffer format";
        release_d3d9_and_clear(state, hooks);
        return false;
    }

    state.has_stencil_208 =
        (depth_fmt == kFormatD15S1 || depth_fmt == kFormatD24S8 || depth_fmt == kFormatD24X4S4)
            ? 1u
            : 0u;

    bool modes_ok = false;
    if (hooks.enumerate_display_modes_hook != nullptr) {
        modes_ok = hooks.enumerate_display_modes_hook(state,
                                                      state.adapter_6c,
                                                      state.device_type_1b0,
                                                      adapter_fmt,
                                                      backbuffer_fmt,
                                                      depth_fmt,
                                                      hooks.user_data);
    } else {
        DisplayModesState dm_state{};
        dm_state.d3d9_70 = state.d3d9_70;
        modes_ok = enumerate_display_modes(dm_state,
                                           state.adapter_6c,
                                           state.device_type_1b0,
                                           adapter_fmt,
                                           backbuffer_fmt,
                                           depth_fmt,
                                           hooks.display_modes_hooks);
        state.modes_27c = std::move(dm_state.modes_27c);
        state.multisample_mask_288 = dm_state.multisample_mask_288;
        if (!modes_ok) {
            state.error_54 = dm_state.error_54;
        }
    }
    if (!modes_ok) {
        release_d3d9_and_clear(state, hooks);
        return false;
    }

    if (state.multisample_type_200 != 0u) {
        auto check_msaa = [&](std::uint32_t fmt, std::int32_t windowed) {
            if (state.d3d9_70 == nullptr || state.d3d9_70->vtable == nullptr ||
                state.d3d9_70->vtable->check_device_multisample_type == nullptr ||
                state.d3d9_70->vtable->check_device_multisample_type(
                    state.d3d9_70,
                    state.adapter_6c,
                    state.device_type_1b0,
                    fmt,
                    windowed,
                    state.multisample_type_200,
                    nullptr) < 0) {
                state.multisample_type_200 = 0u;
            }
        };
        check_msaa(adapter_fmt, 1);
        check_msaa(depth_fmt, 1);
        check_msaa(backbuffer_fmt, 0);
        check_msaa(depth_fmt, 0);
    }

    if (state.effect_enabled_4bc != 0u) {
        state.effect_format_1fc = kFormatR32F;
    }

    state.behavior_flags_1b4 = 0u;
    if ((state.dev_caps_9c & kD3dDevCapsHwTransformAndLight) != 0u && force_sw_vertex == 0u) {
        state.behavior_flags_1b4 = kD3dCreateHardwareVertexProcessing;
        if ((state.dev_caps_9c & kD3dDevCapsPureDevice) != 0u) {
            state.behavior_flags_1b4 =
                kD3dCreateHardwareVertexProcessing | kD3dCreatePureDevice;
        }
    } else {
        state.behavior_flags_1b4 = kD3dCreateSoftwareVertexProcessing;
    }

    state.backbuffer_count_1c4 = 1u;
    state.multisample_quality_1cc = 0u;
    state.swap_effect_1d0 = kD3dSwapEffectDiscard;
    state.focus_window_1d4 = 0u;
    state.backbuffer_format_1c0 = backbuffer_fmt;
    state.depth_format_1e0 = depth_fmt;
    state.enable_auto_depth_stencil_1dc = 0u;
    state.presentation_interval_1ec = 0u;
    return true;
}

const VertexElement9* get_vertex_declaration_elements(std::size_t index) {
    if (index >= kVertexDeclarationCount) {
        return nullptr;
    }
    return kVertexDeclTable[index];
}

bool create_vertex_declarations(VertexDeclarationsState& state,
                                const VertexDeclarationsHooks& hooks) {
    for (std::size_t i = 0; i < kVertexDeclarationCount; ++i) {
        state.strides_31c[i] = kVertexStrideTable[i];
    }

    for (std::size_t i = 0; i < kVertexDeclarationCount; ++i) {
        const std::int32_t hr =
            (hooks.create_vertex_declaration != nullptr)
                ? hooks.create_vertex_declaration(
                      state.device_78, kVertexDeclTable[i], &state.declarations_298[i], hooks.user_data)
                : -1;
        if (hr < 0) {
            state.error_54 =
                "CreateVertexDeclaration() failed. Error: " +
                format_graphics_error_code(hr, hooks.error_hooks);
            if (hooks.destroy_device_hook != nullptr) {
                hooks.destroy_device_hook(state, hooks.user_data);
            }
            return false;
        }
    }
    return true;
}

bool create_graphics_device(GraphicsDeviceCreateState& state,
                            const WindowState& window_bfcc28,
                            const GraphicsDeviceCreateHooks& hooks) {
    auto run_destroy = [&]() {
        if (hooks.destroy_device_hook != nullptr) {
            hooks.destroy_device_hook(state, hooks.user_data);
        }
    };

    state.present_params.focus_window = window_bfcc28.primary_window;

    std::int32_t create_hr = -1;
    if (state.d3d9ex_74 != nullptr) {
        D3dDisplayModeEx fs_mode{};
        D3dDisplayModeEx* fs_mode_ptr = nullptr;
        if (state.present_params.windowed == 0u) {
            fs_mode.size = sizeof(D3dDisplayModeEx);
            fs_mode.width = state.present_params.backbuffer_width;
            fs_mode.height = state.present_params.backbuffer_height;
            fs_mode.refresh_rate = state.present_params.fullscreen_refresh_rate;
            fs_mode.format = state.present_params.backbuffer_format;
            fs_mode.scanline_ordering = 0u;
            fs_mode_ptr = &fs_mode;
        }
        if (hooks.create_device_ex != nullptr) {
            create_hr = hooks.create_device_ex(state.d3d9ex_74,
                                               state.adapter_6c,
                                               state.device_type_1b0,
                                               window_bfcc28.primary_window,
                                               state.behavior_flags_1b4,
                                               &state.present_params,
                                               fs_mode_ptr,
                                               &state.device_ex_7c,
                                               hooks.user_data);
        }
        if (create_hr >= 0) {
            state.device_78 = state.device_ex_7c;
            if (state.device_ex_7c != nullptr && state.device_ex_7c->vtable != nullptr &&
                state.device_ex_7c->vtable->add_ref != nullptr) {
                state.device_ex_7c->vtable->add_ref(state.device_ex_7c);
            }
        }
    } else if (hooks.create_device != nullptr) {
        create_hr = hooks.create_device(state.d3d9_70,
                                        state.adapter_6c,
                                        state.device_type_1b0,
                                        window_bfcc28.primary_window,
                                        state.behavior_flags_1b4,
                                        &state.present_params,
                                        &state.device_78,
                                        hooks.user_data);
    }

    if (create_hr < 0) {
        const PresentParameters56 previous = state.present_params;
        state.fullscreen_4bf = 0u;
        if (hooks.set_viewport_size != nullptr) {
            hooks.set_viewport_size(
                state, kFallbackViewportWidth, kFallbackViewportHeight, hooks.user_data);
        }
        if (hooks.build_presentation_parameters != nullptr) {
            hooks.build_presentation_parameters(state, hooks.user_data);
        }
        if (std::memcmp(&previous, &state.present_params, sizeof(PresentParameters56)) != 0) {
            return create_graphics_device(state, window_bfcc28, hooks);
        }
        state.error_54 =
            "CreateDevice() failed. Error: " +
            format_graphics_error_code(create_hr, hooks.error_hooks);
        run_destroy();
        return false;
    }

    bool colour_ok = false;
    if (hooks.create_colour_targets_hook != nullptr) {
        colour_ok = hooks.create_colour_targets_hook(state, hooks.user_data);
    } else if (state.render_targets != nullptr) {
        state.render_targets->device_78 = state.device_78;
        colour_ok = create_colour_targets(*state.render_targets, hooks.error_hooks);
        if (!colour_ok) {
            state.error_54 = state.render_targets->error_54;
        }
    }
    if (!colour_ok) {
        run_destroy();
        return false;
    }

    bool effect_ok = false;
    if (hooks.create_effect_target_hook != nullptr) {
        effect_ok = hooks.create_effect_target_hook(state, hooks.user_data);
    } else if (state.render_targets != nullptr) {
        state.render_targets->device_78 = state.device_78;
        effect_ok = create_effect_target(*state.render_targets, hooks.error_hooks);
        if (!effect_ok) {
            state.error_54 = state.render_targets->error_54;
        }
    }
    if (!effect_ok) {
        run_destroy();
        return false;
    }

    const std::uint8_t scratch_dynamic = static_cast<std::uint8_t>(state.flag_9e & 1u);
    const std::int32_t scratch_hr =
        (hooks.allocate_scratch != nullptr)
            ? hooks.allocate_scratch(state.scratch_214,
                                     state.device_78,
                                     scratch_dynamic,
                                     kScratchVertexBytes,
                                     kScratchIndexCount,
                                     hooks.user_data)
            : allocate_scratch_buffer(state.scratch_214,
                                      state.device_78,
                                      scratch_dynamic,
                                      kScratchVertexBytes,
                                      kScratchIndexCount);
    if (scratch_hr < 0) {
        state.error_54 =
            "Failed to create scratch buffer. Error: " +
            format_graphics_error_code(scratch_hr, hooks.error_hooks);
        run_destroy();
        return false;
    }

    bool decls_ok = false;
    if (hooks.create_vertex_declarations_hook != nullptr) {
        decls_ok = hooks.create_vertex_declarations_hook(state, hooks.user_data);
    } else if (state.vertex_decls != nullptr) {
        state.vertex_decls->device_78 = state.device_78;
        decls_ok = create_vertex_declarations(*state.vertex_decls, hooks.vertex_decls_hooks);
        if (!decls_ok) {
            state.error_54 = state.vertex_decls->error_54;
        }
    }
    if (!decls_ok) {
        // Matches VA 0x4a38e7: create_vertex_declarations already runs destroy_device on failure.
        return false;
    }

    const std::uint32_t tex_pool =
        (state.device_ex_7c == nullptr) ? kD3dPoolManaged : kD3dPoolDefault;

    auto create_embedded_tex = [&](std::uint32_t data_va,
                                   std::uint32_t data_size,
                                   ComResource** out_tex,
                                   const char* err_prefix) -> bool {
        const std::int32_t hr =
            (hooks.create_texture_from_memory_ex != nullptr)
                ? hooks.create_texture_from_memory_ex(state.device_78,
                                                      data_va,
                                                      data_size,
                                                      kD3dxDefaultNonPow2,
                                                      kD3dxDefaultNonPow2,
                                                      1u,
                                                      0u,
                                                      0u,
                                                      tex_pool,
                                                      kD3dxDefault,
                                                      kD3dxDefault,
                                                      0u,
                                                      out_tex,
                                                      hooks.user_data)
                : -1;
        if (hr < 0) {
            state.error_54 =
                std::string(err_prefix) + format_graphics_error_code(hr, hooks.error_hooks);
            run_destroy();
            return false;
        }
        return true;
    };

    if (!create_embedded_tex(kEmbeddedBlankTextureVa,
                             kEmbeddedBlankTextureSize,
                             &state.blank_texture_204,
                             "D3DXCreateTextureFromFileInMemoryEx(blank) failed Error: ")) {
        return false;
    }
    if (!create_embedded_tex(kEmbeddedDebugFontTextureVa,
                             kEmbeddedDebugFontTextureSize,
                             &state.debug_font_texture_28c,
                             "D3DXCreateTextureFromFileInMemoryEx(debug font) failed Error: ")) {
        return false;
    }
    if (!create_embedded_tex(kEmbeddedDebugBackingTextureVa,
                             kEmbeddedDebugBackingTextureSize,
                             &state.debug_backing_texture_290,
                             "D3DXCreateTextureFromFileInMemoryEx(debug backing) failed Error: ")) {
        return false;
    }

    if (hooks.create_queries_hook != nullptr) {
        hooks.create_queries_hook(state, hooks.user_data);
    } else if (state.query_state != nullptr) {
        state.query_state->device = state.device_78;
        create_device_queries(*state.query_state, hooks.query_hooks);
    }

    if (hooks.reset_defaults_hook != nullptr) {
        hooks.reset_defaults_hook(state, hooks.user_data);
    } else if (state.cached_state != nullptr) {
        reset_device_defaults(*state.cached_state);
    }

    return true;
}

bool startup_graphics(GraphicsStartupState& state,
                      GraphicsStartupGlobals& globals,
                      std::uint32_t instance,
                      const char* command_line,
                      std::int32_t show_cmd,
                      const GraphicsStartupHooks& hooks) {
    for (std::size_t i = 0; i < 2u; ++i) {
        const std::uint32_t ev_auto =
            (hooks.create_event != nullptr) ? hooks.create_event(0, 0, hooks.user_data) : 0u;
        state.handles_458[i] = ev_auto;
        if (ev_auto == 0u) {
            dispatch_startup_message("CreateEvent() failed.", hooks);
            return false;
        }
        const std::uint32_t ev_manual =
            (hooks.create_event != nullptr) ? hooks.create_event(1, 1, hooks.user_data) : 0u;
        state.handles_458[i + 2u] = ev_manual;
        if (ev_manual == 0u) {
            dispatch_startup_message("CreateEvent() failed.", hooks);
            return false;
        }
    }

    if (globals.vector_bfcd18 == nullptr && hooks.allocate_vector_bfcd18 != nullptr) {
        globals.vector_bfcd18 =
            hooks.allocate_vector_bfcd18(kGraphicsStartupVectorReserveCount, hooks.user_data);
    }
    if (globals.shader_manager_bfcd04 == nullptr &&
        hooks.create_shader_manager_bfcd04 != nullptr) {
        globals.shader_manager_bfcd04 = hooks.create_shader_manager_bfcd04(hooks.user_data);
    }
    if (globals.manager_bfcd0c == nullptr && hooks.create_manager_bfcd0c != nullptr) {
        GraphicsManagerState* const mgr = hooks.create_manager_bfcd0c(hooks.user_data);
        if (mgr != nullptr) {
            initialize_graphics_manager_lock(*mgr, hooks.manager_lock_hooks);
        }
        globals.manager_bfcd0c = mgr;
    }
    if (globals.object_bfcd00 == nullptr && hooks.create_object_bfcd00 != nullptr) {
        globals.object_bfcd00 = hooks.create_object_bfcd00(hooks.user_data);
    }
    if (globals.shutdown_buffers_bfcc70 == nullptr &&
        hooks.allocate_shutdown_buffers_bfcc70 != nullptr) {
        ShutdownBufferRecords* const bufs = hooks.allocate_shutdown_buffers_bfcc70(hooks.user_data);
        if (bufs != nullptr) {
            for (ShutdownBufferRecord& rec : bufs->records) {
                rec.begin = nullptr;
                rec.end = nullptr;
                rec.capacity = nullptr;
            }
        }
        globals.shutdown_buffers_bfcc70 = bufs;
    }
    if (globals.object_bfcd10 == nullptr && hooks.create_object_bfcd10 != nullptr) {
        globals.object_bfcd10 = hooks.create_object_bfcd10(hooks.user_data);
    }

    if (hooks.probe_capabilities == nullptr ||
        !hooks.probe_capabilities(state, hooks.user_data)) {
        dispatch_startup_message(state.error_54, hooks);
        return false;
    }

    if (globals.window_bfcc28 == nullptr && hooks.allocate_window_bfcc28 != nullptr) {
        WindowState* const win = hooks.allocate_window_bfcc28(hooks.user_data);
        if (win != nullptr) {
            *win = WindowState{};
            globals.window_field_24 = 0u;
            globals.window_word_28 = 0u;
            globals.window_active_2a = 1u;
        }
        globals.window_bfcc28 = win;
    }

    if (hooks.set_viewport_size != nullptr) {
        hooks.set_viewport_size(
            state, kFallbackViewportWidth, kFallbackViewportHeight, hooks.user_data);
    }
    if (hooks.load_graphics_settings != nullptr) {
        hooks.load_graphics_settings(state, hooks.user_data);
    }
    if (hooks.apply_command_line_options != nullptr) {
        hooks.apply_command_line_options(state, command_line, hooks.user_data);
    }
    if (hooks.build_presentation_parameters != nullptr) {
        hooks.build_presentation_parameters(state, hooks.user_data);
    }

    const char16_t* title = nullptr;
    if (hooks.get_localized_title != nullptr) {
        title = hooks.get_localized_title(hooks.user_data);
    } else if (hooks.message_hooks.get_service != nullptr) {
        StartupMessageService* const svc =
            hooks.message_hooks.get_service(hooks.message_hooks.user_data);
        if (svc != nullptr && svc->vtable != nullptr && svc->vtable->get_wide_string != nullptr) {
            title = svc->vtable->get_wide_string(svc, kStartupMessageTitleId);
        }
    }

    const bool window_ok =
        (hooks.create_primary_window != nullptr) &&
        hooks.create_primary_window(globals.window_bfcc28,
                                    instance,
                                    state.window_pos_x_20c,
                                    state.window_pos_y_210,
                                    state.requested_width_48c,
                                    state.requested_height_490,
                                    state.fullscreen_4bf,
                                    title,
                                    show_cmd,
                                    hooks.user_data);
    if (!window_ok) {
        if (hooks.destroy_device != nullptr) {
            hooks.destroy_device(state, hooks.user_data);
        }
        dispatch_startup_message(state.error_54, hooks);
        return false;
    }

    const bool device_ok =
        (hooks.create_device != nullptr) && hooks.create_device(state, hooks.user_data);
    if (!device_ok) {
        if (hooks.cleanup_window != nullptr) {
            hooks.cleanup_window(globals.window_bfcc28, hooks.user_data);
        }
        if (hooks.destroy_device != nullptr) {
            hooks.destroy_device(state, hooks.user_data);
        }
        dispatch_startup_message(state.error_54, hooks);
        return false;
    }

    state.worker_device_3a0 = state.device_78;
    if (state.worker_device_3a0 != nullptr && state.worker_device_3a0->vtable != nullptr &&
        state.worker_device_3a0->vtable->add_ref != nullptr) {
        state.worker_device_3a0->vtable->add_ref(state.worker_device_3a0);
    }
    state.worker_thread_id_3a4 =
        (hooks.get_current_thread_id != nullptr) ? hooks.get_current_thread_id(hooks.user_data)
                                                 : 0u;

    if (hooks.initialize_target_dims != nullptr) {
        hooks.initialize_target_dims(globals.manager_bfcd0c,
                                     static_cast<std::int32_t>(state.backbuffer_width_1b8),
                                     static_cast<std::int32_t>(state.backbuffer_height_1bc),
                                     hooks.user_data);
    } else if (globals.manager_bfcd0c != nullptr) {
        initialize_render_target_dimensions(globals.manager_bfcd0c->dims,
                                            static_cast<std::int32_t>(state.backbuffer_width_1b8),
                                            static_cast<std::int32_t>(state.backbuffer_height_1bc));
    }

    const bool shaders_ok =
        (hooks.setup_shaders != nullptr) &&
        hooks.setup_shaders(globals.shader_manager_bfcd04, hooks.user_data);
    if (!shaders_ok) {
        state.flushing_414 = 1u;
        if (hooks.flush_worker_resources != nullptr) {
            hooks.flush_worker_resources(state, hooks.user_data);
        }
        if (state.worker_device_3a0 != nullptr && state.worker_device_3a0->vtable != nullptr &&
            state.worker_device_3a0->vtable->release != nullptr) {
            state.worker_device_3a0->vtable->release(state.worker_device_3a0);
        }
        state.worker_device_3a0 = nullptr;
        state.flushing_414 = 0u;
        if (hooks.cleanup_window != nullptr) {
            hooks.cleanup_window(globals.window_bfcc28, hooks.user_data);
        }
        if (hooks.destroy_device != nullptr) {
            hooks.destroy_device(state, hooks.user_data);
        }
        dispatch_startup_message("Failed to create basic vertex / pixel shaders", hooks);
        return false;
    }

    if (hooks.measure_frame_interval != nullptr) {
        hooks.measure_frame_interval(state, hooks.user_data);
    }

    std::int64_t qpc = 0;
    if (hooks.query_performance_counter != nullptr) {
        hooks.query_performance_counter(&qpc, hooks.user_data);
    }
    state.startup_qpc_low_4c0 = static_cast<std::uint32_t>(static_cast<std::uint64_t>(qpc));
    state.shutting_down_50 = 0u;
    return true;
}

void update_model_viewer_overlay(ModelViewerOverlayState& state,
                                 std::int32_t tick_count,
                                 float tick_scale,
                                 const ModelViewerOverlayHooks& hooks) {
    ModelViewerOverlayDebugOutput* const debug_out =
        (hooks.get_debug_output != nullptr) ? hooks.get_debug_output(hooks.user_data) : nullptr;

    state.viewer.elapsed = static_cast<float>(tick_count) * tick_scale;
    if (hooks.update_transform != nullptr) {
        hooks.update_transform(state.viewer, hooks.user_data);
    } else {
        update_model_viewer_transform(state.viewer, hooks.transform_hooks);
    }

    if (state.model_08 == nullptr) {
        return;
    }

    if (state.viewer.hide_diagnostics == 0u) {
        emit_overlay_line(debug_out, 2, 2, 10, "Model Viewer", "Model Viewer");

        float bounds[3]{0.0f, 0.0f, 0.0f};
        float aux_bounds[3]{0.0f, 0.0f, 0.0f};
        const bool loaded =
            (debug_out != nullptr && debug_out->get_model_bounds != nullptr) &&
            debug_out->get_model_bounds(
                debug_out, state.model_08->handle_24, bounds, aux_bounds, 1u, debug_out->user_data);
        if (loaded) {
            const char* const model_name =
                (hooks.get_model_name != nullptr)
                    ? hooks.get_model_name(state.model_08->handle_24, hooks.user_data)
                    : "";
            char line[256]{};
            std::snprintf(line, sizeof(line), "Model : %s", model_name != nullptr ? model_name : "");
            emit_overlay_line(debug_out, 2, 4, 13, line, "Model : %s");

            std::snprintf(line,
                          sizeof(line),
                          "Bounds: %f %f %f",
                          static_cast<double>(bounds[0]),
                          static_cast<double>(bounds[1]),
                          static_cast<double>(bounds[2]));
            emit_overlay_line(debug_out, 2, 5, 14, line, "Bounds: %f %f %f");

            emit_overlay_line(debug_out,
                              2,
                              13,
                              13,
                              "Press AUX1(X) to show bone names",
                              "Press AUX1(X) to show bone names");
            emit_overlay_line(debug_out,
                              2,
                              14,
                              13,
                              "Press AUX2(Y) to show bones",
                              "Press AUX2(Y) to show bones");
            emit_overlay_line(debug_out,
                              2,
                              15,
                              13,
                              "Press START(Enter) to show render stats",
                              "Press START(Enter) to show render stats");
        } else {
            emit_overlay_line(debug_out, 2, 4, 12, "Model not loaded", "Model not loaded");
        }
    }

    ModelViewerAnimationResource* const anim_res =
        (hooks.acquire_animation != nullptr)
            ? hooks.acquire_animation(state.model_08, hooks.user_data)
            : nullptr;

    if (anim_res != nullptr && anim_res->tracks_begin != nullptr &&
        anim_res->tracks_end != nullptr && anim_res->tracks_end > anim_res->tracks_begin &&
        anim_res->tracks_begin[0] != nullptr) {
        ModelViewerAnimationTrack* const track0 = anim_res->tracks_begin[0];
        const float frame_count_f =
            static_cast<float>(static_cast<double>(track0->frame_count_14));
        const std::int32_t total_frames = static_cast<std::int32_t>(frame_count_f);
        std::int32_t current_frame = 0;
        if (total_frames > 0) {
            current_frame = static_cast<std::int32_t>(track0->current_time_10) % total_frames;
        }

        const std::size_t bone_count =
            (state.bones_begin_12c != nullptr && state.bones_end_130 != nullptr &&
             state.bones_end_130 >= state.bones_begin_12c)
                ? static_cast<std::size_t>(state.bones_end_130 - state.bones_begin_12c)
                : 0u;

        if (state.viewer.hide_diagnostics == 0u) {
            char line[128]{};
            std::snprintf(line, sizeof(line), "Frames: %04d / %04d", current_frame, total_frames);
            emit_overlay_line(debug_out, 2, 7, 14, line, "Frames: %04d / %04d");

            std::snprintf(line,
                          sizeof(line),
                          "Bones : %04d",
                          static_cast<std::int32_t>(bone_count));
            emit_overlay_line(debug_out, 2, 8, 14, line, "Bones : %04d");
        }

        auto btn = [&](std::uint32_t mask) -> bool {
            return hooks.controller_button_pressed != nullptr &&
                   hooks.controller_button_pressed(0u, mask, hooks.user_data);
        };
        if (btn(kModelViewerBtnTogglePause)) {
            track0->paused_2a = (track0->paused_2a == 0u) ? 1u : 0u;
        } else if (btn(kModelViewerBtnStepFrame)) {
            track0->current_time_10 += 1.0f;
        } else if (btn(kModelViewerBtnToggleBoneNames)) {
            state.viewer.hide_diagnostics = (state.viewer.hide_diagnostics == 0u) ? 1u : 0u;
        } else if (btn(kModelViewerBtnToggleBones)) {
            state.show_bones_139 = (state.show_bones_139 == 0u) ? 1u : 0u;
        } else if (btn(kModelViewerBtnToggleRenderStats)) {
            state.show_render_stats_13a = (state.show_render_stats_13a == 0u) ? 1u : 0u;
        }

        if (state.viewer.hide_diagnostics != 0u && bone_count != 0u) {
            for (std::size_t i = 0; i < bone_count; ++i) {
                emit_overlay_line(debug_out, 2, 2, 10, "BONE NAMES", "BONE NAMES");
                const std::uint32_t idx_u32 = static_cast<std::uint32_t>(i);
                const std::uint32_t col = idx_u32 / kModelViewerBoneColumnRows;
                const std::uint32_t row = (idx_u32 % kModelViewerBoneColumnRows) + 5u;
                const std::int32_t x =
                    static_cast<std::int32_t>(col * kModelViewerBoneColumnWidth + 2u);
                emit_overlay_line(debug_out,
                                  x,
                                  static_cast<std::int32_t>(row),
                                  14,
                                  state.bones_begin_12c[i].name_04,
                                  "%s");
            }
        }

        if (state.show_bones_139 != 0u) {
            static constexpr float kRedColour[4] = {1.0f, 0.0f, 0.0f, 1.0f};
            if (hooks.debug_draw_set_color != nullptr) {
                hooks.debug_draw_set_color(kRedColour, hooks.user_data);
            }
            for (std::size_t i = 0; i < bone_count; ++i) {
                if (hooks.debug_draw_sphere != nullptr) {
                    hooks.debug_draw_sphere(state.bones_begin_12c[i].position_48,
                                            kModelViewerBoneSphereRadius,
                                            hooks.user_data);
                }
            }
        }

        if (debug_out != nullptr) {
            debug_out->stats_mask_0c =
                (state.show_render_stats_13a != 0u) ? kModelViewerRenderStatsMask : 0u;
        }
    }

    if (anim_res != nullptr) {
        if (--anim_res->ref_count == 0u && anim_res->destroy != nullptr) {
            anim_res->destroy(anim_res, 1u);
        }
    }
}

namespace {

inline std::uint32_t read_le32_bytes(const std::uint8_t* ptr) {
    return static_cast<std::uint32_t>(ptr[0]) |
           (static_cast<std::uint32_t>(ptr[1]) << 8u) |
           (static_cast<std::uint32_t>(ptr[2]) << 16u) |
           (static_cast<std::uint32_t>(ptr[3]) << 24u);
}

inline float read_le_f32_bytes(const std::uint8_t* ptr) {
    const std::uint32_t bits = read_le32_bytes(ptr);
    float out = 0.0f;
    std::memcpy(&out, &bits, sizeof(out));
    return out;
}

inline std::uint32_t record24_span_count_u32(const std::uint8_t* first,
                                             const std::uint8_t* last) {
    if (first == nullptr || last == nullptr || last <= first) {
        return 0u;
    }
    const std::size_t bytes = static_cast<std::size_t>(last - first);
    return static_cast<std::uint32_t>(bytes / kRecord24Stride);
}

} // namespace

void release_graphics_device(GraphicsDeviceReleaseState& state,
                             const GraphicsDeviceReleaseHooks& hooks) {
    if (state.resources.resource_07c != nullptr) {
        return;
    }

    if (hooks.clear_texture_cache != nullptr) {
        hooks.clear_texture_cache(state, hooks.user_data);
    } else if (state.texture_cache != nullptr) {
        clear_device_texture_cache(*state.texture_cache, 0u);
    }

    if (hooks.lock_hooks.enter_lock != nullptr) {
        hooks.lock_hooks.enter_lock(state.lock_a84, hooks.lock_hooks.user_data);
    }

    for (std::size_t idx = 0u;; ++idx) {
        if (state.registered_begin_a78 == nullptr ||
            state.registered_end_a7c == nullptr ||
            state.registered_end_a7c <= state.registered_begin_a78) {
            break;
        }
        const std::size_t count =
            static_cast<std::size_t>(state.registered_end_a7c - state.registered_begin_a78);
        if (idx >= count) {
            break;
        }
        GraphicsReleasable* const entry = state.registered_begin_a78[idx];
        if (entry != nullptr && entry->vtable != nullptr &&
            entry->vtable->on_device_lost != nullptr) {
            entry->vtable->on_device_lost(entry);
        }
    }

    if (state.manager_bfcd0c != nullptr && state.manager_bfcd0c->vtable != nullptr &&
        state.manager_bfcd0c->vtable->on_device_lost != nullptr) {
        state.manager_bfcd0c->vtable->on_device_lost(state.manager_bfcd0c);
    }

    if (hooks.release_queries != nullptr) {
        hooks.release_queries(state.resources, hooks.user_data);
    } else {
        release_device_queries(state.resources);
    }

    // Two interleaved colour target pairs: +0x428,+0x420 then +0x42c,+0x424.
    for (std::size_t i = 0u; i != 2u; ++i) {
        ComResource* current = state.resources.resources_420[i + 2u];
        release_com(current);
        current = advance_com(state.resources.resources_420[i + 2u],
                              state.resources.resources_420[i]);
        release_com(current);
        state.resources.resources_420[i] = nullptr;
    }

    ComResource** const target_chain[] = {
        &state.resources.resource_430,
        &state.resources.resource_438,
        &state.resources.resource_434,
        &state.resources.resource_440,
        &state.resources.resource_43c,
        &state.resources.resource_448,
        &state.resources.resource_444,
    };
    ComResource* current = *target_chain[0];
    release_com(current);
    for (std::size_t i = 0u; i + 1u < sizeof(target_chain) / sizeof(target_chain[0]); ++i) {
        current = advance_com(*target_chain[i], *target_chain[i + 1u]);
        release_com(current);
    }
    *target_chain[sizeof(target_chain) / sizeof(target_chain[0]) - 1u] = nullptr;

    // Separate scratch buffer release chain: +0x21c, +0x218, +0x214.
    current = state.resources.resource_21c;
    release_com(current);
    current = advance_com(state.resources.resource_21c, state.resources.resource_218);
    release_com(current);
    current = advance_com(state.resources.resource_218, state.resources.resource_214);
    release_com(current);
    state.resources.resource_214 = nullptr;

    for (auto& word : state.resources.state_220) {
        word = 0u;
    }
    state.device_lost_a74 = 1u;

    if (hooks.lock_hooks.leave_lock != nullptr) {
        hooks.lock_hooks.leave_lock(state.lock_a84, hooks.lock_hooks.user_data);
    }
}

void reallocate_record24_vector(Record24Vector& vec,
                                std::uint32_t new_capacity,
                                const GraphicsVectorHooks& hooks) {
    std::uint8_t* const storage =
        static_cast<std::uint8_t*>(allocate_record24_storage(new_capacity, hooks));
    if (new_capacity != 0u && storage == nullptr) {
        return;
    }

    copy_record24_range(vec.begin, vec.end, storage);

    const std::uint32_t used_count = record24_span_count_u32(vec.begin, vec.end);
    if (vec.begin != nullptr) {
        deallocate_graphics_vector_storage(vec.begin, hooks);
    }

    const std::uintptr_t base = reinterpret_cast<std::uintptr_t>(storage);
    vec.begin = storage;
    vec.capacity_end = reinterpret_cast<std::uint8_t*>(
        base + static_cast<std::size_t>(new_capacity) * kRecord24Stride);
    vec.end = reinterpret_cast<std::uint8_t*>(
        base + static_cast<std::size_t>(used_count) * kRecord24Stride);
}

void ensure_record24_spare(Record24Vector& vec,
                           std::uint32_t unused_arg,
                           const Record24VectorHooks& hooks) {
    (void)unused_arg;
    const std::uint32_t spare = record24_span_count_u32(vec.end, vec.capacity_end);
    if (spare >= 1u) {
        return;
    }

    const std::uint32_t size = record24_span_count_u32(vec.begin, vec.end);
    if (kRecord24MaxCount - size < 1u) {
        if (hooks.length_error != nullptr) {
            hooks.length_error("vector<T> too long", hooks.user_data);
        }
        return;
    }

    const std::uint32_t required = size + 1u;
    const std::uint32_t capacity = record24_span_count_u32(vec.begin, vec.capacity_end);
    const std::uint32_t half = capacity >> 1u;
    std::uint32_t new_capacity =
        (kRecord24MaxCount - half >= capacity) ? (capacity + half) : 0u;
    if (new_capacity < required) {
        new_capacity = required;
    }

    if (hooks.reallocate_override != nullptr) {
        hooks.reallocate_override(vec, new_capacity, hooks.user_data);
    } else {
        reallocate_record24_vector(vec, new_capacity, hooks.storage_hooks);
    }
}

void insert_record24_range(Record24Vector& vec,
                           std::uint8_t* pos,
                           const void* first,
                           const void* last,
                           const Record24VectorHooks& hooks) {
    const auto* const first_bytes = static_cast<const std::uint8_t*>(first);
    const auto* const last_bytes = static_cast<const std::uint8_t*>(last);
    const std::uint32_t count = record24_span_count_u32(first_bytes, last_bytes);
    if (count == 0u) {
        return;
    }

    const std::uint32_t spare = record24_span_count_u32(vec.end, vec.capacity_end);
    if (spare < count) {
        const std::uint32_t old_size = record24_span_count_u32(vec.begin, vec.end);
        if (kRecord24MaxCount - old_size < count) {
            if (hooks.length_error != nullptr) {
                hooks.length_error("vector<T> too long", hooks.user_data);
            }
            return;
        }

        const std::uint32_t required = old_size + count;
        const std::uint32_t capacity = record24_span_count_u32(vec.begin, vec.capacity_end);
        const std::uint32_t half = capacity >> 1u;
        std::uint32_t new_capacity =
            (kRecord24MaxCount - half >= capacity) ? (capacity + half) : 0u;
        if (new_capacity < required) {
            new_capacity = required;
        }

        std::uint8_t* const storage = static_cast<std::uint8_t*>(
            allocate_record24_storage(new_capacity, hooks.storage_hooks));
        if (new_capacity != 0u && storage == nullptr) {
            return;
        }

        std::uint8_t* const after_prefix = copy_record24_range(vec.begin, pos, storage);
        std::uint8_t* const after_inserted = copy_record24_range(first_bytes, last_bytes, after_prefix);
        copy_record24_range(pos, vec.end, after_inserted);

        const std::uint32_t new_size = count + record24_span_count_u32(vec.begin, vec.end);
        if (vec.begin != nullptr) {
            deallocate_graphics_vector_storage(vec.begin, hooks.storage_hooks);
        }

        const std::uintptr_t base = reinterpret_cast<std::uintptr_t>(storage);
        vec.begin = storage;
        vec.capacity_end = reinterpret_cast<std::uint8_t*>(
            base + static_cast<std::size_t>(new_capacity) * kRecord24Stride);
        vec.end = reinterpret_cast<std::uint8_t*>(
            base + static_cast<std::size_t>(new_size) * kRecord24Stride);
        return;
    }

    copy_record24_range(first_bytes, last_bytes, vec.end);
    std::uint8_t* const old_end = vec.end;
    const std::size_t added_bytes = static_cast<std::size_t>(count) * kRecord24Stride;
    std::uint8_t* const new_end = old_end + added_bytes;
    if (pos != old_end && old_end != new_end) {
        rotate_record24_range(pos, old_end, new_end);
    }
    vec.end = new_end;
}

void flush_texture_resource_manager(TextureResourceManagerState& state,
                                    const TextureResourceFlushHooks& hooks) {
    if (hooks.lock_hooks.enter_lock != nullptr) {
        hooks.lock_hooks.enter_lock(state.outer_lock_20, hooks.lock_hooks.user_data);
        hooks.lock_hooks.enter_lock(state.inner_lock_08, hooks.lock_hooks.user_data);
    }

    state.active_records_50.swap(state.incoming_records_38);
    state.active_releases_5c.swap(state.incoming_releases_44);

    if (hooks.lock_hooks.leave_lock != nullptr) {
        hooks.lock_hooks.leave_lock(state.inner_lock_08, hooks.lock_hooks.user_data);
    }

    // Clear duplicate payload ownership and delay count on retained entries matching active targets.
    for (const auto& active : state.active_records_50) {
        for (auto& retained : state.retained_records_68) {
            if (retained.target == active.target) {
                retained.payload = nullptr;
                retained.delay_frames = 0u;
            }
        }
    }

    state.active_records_50.insert(state.active_records_50.end(),
                                   state.retained_records_68.begin(),
                                   state.retained_records_68.end());
    state.retained_records_68.clear();

    for (auto& rec : state.active_records_50) {
        if (rec.delay_frames != 0u) {
            --rec.delay_frames;
            state.retained_records_68.push_back(rec);
            continue;
        }

        if (rec.payload != nullptr) {
            if (rec.obsolete_com == nullptr && state.shutting_down_74 == 0u) {
                std::uint32_t image_type = 2u;
                if (rec.payload_size >= 4u) {
                    const std::uint32_t magic0 = read_le32_bytes(rec.payload);
                    if (magic0 == kDdsMagic) {
                        image_type = 4u;
                    } else if (rec.payload_size >= 8u &&
                               magic0 == kPngSignatureLo &&
                               read_le32_bytes(rec.payload + 4u) == kPngSignatureHi) {
                        image_type = 3u;
                    }
                }

                std::uint32_t mip_levels = 1u;
                bool uploaded_cube = false;
                if (image_type == 4u) {
                    const std::uint32_t dds_mips =
                        (rec.payload_size >= 0x20u) ? read_le32_bytes(rec.payload + 0x1cu) : 0u;
                    mip_levels = (dds_mips != 0u) ? dds_mips : 1u;
                    const std::uint32_t dds_caps2 =
                        (rec.payload_size >= 0x74u) ? read_le32_bytes(rec.payload + 0x70u) : 0u;
                    if ((dds_caps2 & kDdsCaps2CubeMap) != 0u) {
                        ComResource* cube_texture = nullptr;
                        if (hooks.create_cube_texture_from_memory != nullptr) {
                            hooks.create_cube_texture_from_memory(state.device_00,
                                                                  rec.payload,
                                                                  rec.payload_size,
                                                                  &cube_texture,
                                                                  hooks.user_data);
                        }
                        if (rec.target != nullptr) {
                            rec.target->texture_08 = cube_texture;
                        }
                        uploaded_cube = true;
                    }
                }

                if (!uploaded_cube) {
                    const std::uint32_t pool =
                        (state.graphics_device_ex_7c == nullptr) ? kD3dPoolManaged : kD3dPoolDefault;
                    if (hooks.create_texture_from_memory_ex != nullptr) {
                        hooks.create_texture_from_memory_ex(
                            state.device_00,
                            rec.payload,
                            rec.payload_size,
                            kD3dxDefaultNonPow2,
                            kD3dxDefaultNonPow2,
                            mip_levels,
                            0u,
                            0u,
                            pool,
                            kD3dxDefault,
                            kD3dxDefault,
                            0u,
                            nullptr,
                            nullptr,
                            (rec.target != nullptr) ? &rec.target->texture_08 : nullptr,
                            hooks.user_data);
                    }
                }
            }
            // Original .L543151 skips COM release whenever payload != nullptr.
            continue;
        }

        if (rec.obsolete_com != nullptr) {
            release_com(rec.obsolete_com);
            rec.obsolete_com = nullptr;
        }
    }

    for (ComResource* resource : state.active_releases_5c) {
        release_com(resource);
    }

    state.active_records_50.clear();
    state.active_releases_5c.clear();

    if (hooks.lock_hooks.leave_lock != nullptr) {
        hooks.lock_hooks.leave_lock(state.outer_lock_20, hooks.lock_hooks.user_data);
    }
}

bool setup_eadb_model(EadbModelState& model, const EadbSetupHooks& hooks) {
    const std::uint8_t* const base = model.raw_data_3c;
    model.header_44 = base;

    if (base == nullptr || read_le32_bytes(base) != kEadbMagic ||
        read_le32_bytes(base + 0x04u) != kEadbVersion) {
        model.header_44 = nullptr;
        return false;
    }

    const std::uint32_t count_0c = read_le32_bytes(base + 0x0cu);
    const std::uint32_t count_18 = read_le32_bytes(base + 0x18u);
    const std::uint32_t count_14 = read_le32_bytes(base + 0x14u);
    if (count_0c == 0u || count_18 == 0u || count_14 == 0u) {
        // Original jumps to fail without clearing header_44.
        return false;
    }

    model.section_48 = base + read_le32_bytes(base + 0x44u);
    model.optional_section_4c =
        (read_le32_bytes(base + 0x10u) != 0u) ? (base + read_le32_bytes(base + 0x48u)) : nullptr;
    model.section_50 = base + read_le32_bytes(base + 0x54u);
    model.section_54 = base + read_le32_bytes(base + 0x4cu);
    model.section_58 = base + read_le32_bytes(base + 0x58u);
    model.section_5c = base + read_le32_bytes(base + 0x5cu);
    model.section_60 = base + read_le32_bytes(base + 0x60u);

    const std::size_t bitset_bytes = static_cast<std::size_t>((count_14 >> 3u) + 1u);
    void* const bits = (hooks.allocate_bytes != nullptr)
                           ? hooks.allocate_bytes(bitset_bytes, hooks.user_data)
                           : ::operator new(bitset_bytes, std::nothrow);
    model.visibility_bits_64 = static_cast<std::uint8_t*>(bits);
    if (hooks.memset_bytes != nullptr) {
        hooks.memset_bytes(bits, 0xff, bitset_bytes, hooks.user_data);
    } else if (bits != nullptr) {
        std::memset(bits, 0xff, bitset_bytes);
    }

    const std::uint8_t* const hdr = model.header_44;
    model.field_68 = read_le32_bytes(hdr + 0x7cu);

    const float extent_x = read_le_f32_bytes(hdr + 0x64u);
    const float extent_y = read_le_f32_bytes(hdr + 0x68u);
    const float extent_z = read_le_f32_bytes(hdr + 0x6cu);
    const float half_y = extent_y * kEadbHalfExtentScale;
    const float half_x = extent_x * kEadbHalfExtentScale;
    const float sum_xy = (half_y * half_y) + (half_x * half_x);
    const float half_z = extent_z * kEadbHalfExtentScale;
    const float sum_xyz = sum_xy + (half_z * half_z);

    model.bounding_radius_6c =
        (hooks.sqrt_float != nullptr)
            ? hooks.sqrt_float(sum_xyz, hooks.user_data)
            : static_cast<float>(std::sqrt(static_cast<double>(sum_xyz)));
    return true;
}

namespace {

inline std::uint32_t trunc_float_to_u32(float value) {
    // Matches MSVC __ftoui3 (0x8f8f50) for finite non-negative in-range floats;
    // returns 0x80000000u on non-finite or out-of-range inputs without C++ UB.
    if (!std::isfinite(value) || value < 0.0f || value >= 4294967296.0f) {
        return 0x80000000u;
    }
    return static_cast<std::uint32_t>(value);
}

// Exact 225-entry shader pair creation sequence from Decomp/native/shader_setup.S
// (VA 0x52db30..0x52f4bb): {slot_index = (offset - 8) / 16, vertex_va, pixel_va}.
constexpr ShaderSetupDescriptor kShaderSetupTable[kShaderSetupCount] = {
    {  0u, 0x009e97c0u, 0x009a67c0u}, {  1u, 0x009e97c0u, 0x009baea8u}, {  2u, 0x009e97c0u, 0x009a0910u},
    {  3u, 0x009e97c0u, 0x009ce768u}, {  4u, 0x009e97c0u, 0x0099f810u}, {  5u, 0x009e97c0u, 0x009c2c08u},
    {  6u, 0x009e97c0u, 0x009cc6b0u}, {  7u, 0x009e4280u, 0x009e3600u}, {  8u, 0x009b1258u, 0x009e80a0u},
    {  9u, 0x009cb928u, 0x009eb160u}, {202u, 0x009dc570u, 0x009e1bc8u}, {203u, 0x009a42b0u, 0x0099d488u},
    { 10u, 0x009b2f70u, 0x009bbe98u}, { 11u, 0x009af528u, 0x009afd10u}, { 12u, 0x009b3fd8u, 0x0099f728u},
    { 13u, 0x009c86b0u, 0x009b2b28u}, { 14u, 0x009a64d8u, 0x0099f4f0u}, { 15u, 0x009b3cf0u, 0x009e3430u},
    { 16u, 0x009a3420u, 0x009dc1f8u}, { 17u, 0x009cdf08u, 0x009dfa38u}, { 18u, 0x009a3fa0u, 0x009ee018u},
    { 19u, 0x009e0fa8u, 0x009a2d80u}, { 20u, 0x009cadd8u, 0x009ae1b0u}, { 22u, 0x009ac898u, 0x009c1c18u},
    { 23u, 0x009db4d8u, 0x009a0d70u}, { 24u, 0x009b44b0u, 0x009a8ac0u}, { 21u, 0x009bcb58u, 0x009aebb0u},
    { 25u, 0x009e0e48u, 0x009e2be0u}, { 26u, 0x009e0e48u, 0x009bb2f8u}, { 27u, 0x009b39e0u, 0x009c7118u},
    { 28u, 0x009a8f30u, 0x009d0190u}, { 29u, 0x009ab2c8u, 0x009b1e28u}, { 30u, 0x009cd390u, 0x009bc5b8u},
    { 31u, 0x009a7e58u, 0x009dd288u}, { 32u, 0x009b1ce8u, 0x009e16a8u}, { 33u, 0x009d3630u, 0x009d09a8u},
    { 34u, 0x009cec18u, 0x009b63c0u}, { 35u, 0x009a5340u, 0x009da510u}, { 36u, 0x009ad3f0u, 0x009a3dc8u},
    { 37u, 0x009e70d8u, 0x009a7018u}, { 38u, 0x009d7648u, 0x009da3a8u}, { 39u, 0x009b6960u, 0x009ed220u},
    { 40u, 0x009b6960u, 0x009a68a0u}, { 41u, 0x009b6960u, 0x009ba570u}, { 42u, 0x009c3820u, 0x009d8110u},
    { 43u, 0x009d3b98u, 0x009a9f40u}, { 44u, 0x009ae9f8u, 0x009afe68u}, { 45u, 0x009e5488u, 0x009b5fc0u},
    { 52u, 0x009e5d10u, 0x009b5028u}, { 53u, 0x009e5d10u, 0x0099d580u}, { 46u, 0x009de460u, 0x009ea358u},
    { 47u, 0x009e8ca8u, 0x009dd048u}, { 48u, 0x009df268u, 0x009da6d8u}, { 49u, 0x009e8e28u, 0x009a0ee8u},
    { 50u, 0x009df268u, 0x009acff0u}, { 51u, 0x009e8e28u, 0x009b34a0u}, { 54u, 0x009e5b50u, 0x009d0df0u},
    { 55u, 0x009a2e40u, 0x009d8c60u}, { 56u, 0x009d9e20u, 0x009ca3b8u}, { 77u, 0x009c2d00u, 0x009cbe00u},
    { 78u, 0x009cef28u, 0x009d2858u}, { 79u, 0x009c2d00u, 0x009c72a0u}, { 80u, 0x009a71e8u, 0x009e3088u},
    {126u, 0x009eaf00u, 0x009cd4d0u}, {127u, 0x009a5b08u, 0x009a5940u}, { 57u, 0x009b4b90u, 0x009cd620u},
    { 58u, 0x009a0128u, 0x009cf1b0u}, { 59u, 0x009daaf8u, 0x009eba78u}, { 60u, 0x009c19b8u, 0x009dc0d0u},
    {215u, 0x009adff0u, 0x009d3280u}, {216u, 0x009c0900u, 0x009a21f8u}, {217u, 0x009c13e0u, 0x009e55a0u},
    {218u, 0x009c2188u, 0x009b1f68u}, {219u, 0x009eda78u, 0x009a3110u}, {220u, 0x009a54a0u, 0x009c3938u},
    {221u, 0x009c3cd0u, 0x009a7fe8u}, {222u, 0x009abe78u, 0x009a07e8u}, {223u, 0x009bc9b8u, 0x009c36b0u},
    {224u, 0x009ab408u, 0x009c51b8u}, { 61u, 0x009eab98u, 0x009e46e0u}, { 62u, 0x009e51e0u, 0x009ec5f8u},
    { 63u, 0x009c55a0u, 0x009c4d20u}, { 64u, 0x009defe0u, 0x009c4af0u}, { 65u, 0x009c19b8u, 0x009ac9d8u},
    { 66u, 0x009e9f58u, 0x009cb448u}, { 67u, 0x009cccb0u, 0x009dc0d0u}, { 68u, 0x009cccb0u, 0x009ac9d8u},
    { 69u, 0x009c19b8u, 0x009e6f68u}, { 70u, 0x009cccb0u, 0x009e6f68u}, { 71u, 0x009c19b8u, 0x009c1640u},
    { 72u, 0x009cccb0u, 0x009c1640u}, { 73u, 0x0099d9f0u, 0x009a2898u}, { 74u, 0x009d7968u, 0x009c9f78u},
    { 75u, 0x009d7760u, 0x009cb1a8u}, { 76u, 0x009ac6b0u, 0x009caf18u}, { 81u, 0x009deaf8u, 0x009c0f30u},
    { 83u, 0x009e6900u, 0x009b8068u}, { 82u, 0x009beb20u, 0x009dcac0u}, { 85u, 0x009be308u, 0x009c66a0u},
    { 84u, 0x009dd6d8u, 0x009a7580u}, { 86u, 0x009d8eb8u, 0x009de6f8u}, { 88u, 0x009d3770u, 0x009c0ac0u},
    { 87u, 0x009d5fa0u, 0x009a9500u}, { 89u, 0x009de018u, 0x009a1468u}, { 90u, 0x009bba70u, 0x0099ed18u},
    { 91u, 0x009acb28u, 0x009ecbf0u}, { 92u, 0x009d86c8u, 0x009c7458u}, { 93u, 0x009bf6a8u, 0x009c4578u},
    { 94u, 0x009d2b18u, 0x009a9a00u}, { 95u, 0x009c1e70u, 0x009d7b28u}, { 96u, 0x009b8988u, 0x009bcc98u},
    { 97u, 0x009ad530u, 0x009d7b28u}, { 98u, 0x009ad530u, 0x009bcc98u}, { 99u, 0x009ae650u, 0x009d7b28u},
    {100u, 0x009b48f0u, 0x009c79e0u}, {101u, 0x009ab028u, 0x0099f218u}, {102u, 0x009a9240u, 0x009dbd88u},
    {103u, 0x009df380u, 0x009a8190u}, {104u, 0x009e1f90u, 0x009caab0u}, {105u, 0x009ca0f8u, 0x009b7c88u},
    {106u, 0x009c5878u, 0x009c5b38u}, {107u, 0x009ce958u, 0x009bfaf0u}, {108u, 0x009ce958u, 0x009db9b0u},
    {111u, 0x009a3cd0u, 0x009e2e48u}, {112u, 0x009e4168u, 0x009c3e90u}, {113u, 0x009a2c68u, 0x009db7b0u},
    {114u, 0x009a1970u, 0x009aeb10u}, {115u, 0x009d7380u, 0x009a9970u}, {116u, 0x009b3190u, 0x009cb620u},
    {117u, 0x009e1c58u, 0x009cd9e0u}, {118u, 0x009c3bb8u, 0x009b7bd8u}, {119u, 0x009a8ce0u, 0x0099eb80u},
    {120u, 0x009a8ce0u, 0x009db618u}, {121u, 0x009a8ce0u, 0x009e3298u}, {122u, 0x009a7c98u, 0x009e2af8u},
    {123u, 0x009a7c98u, 0x009b5288u}, {124u, 0x009a7c98u, 0x009d00a8u}, {125u, 0x0099fe20u, 0x009d7ef8u},
    {128u, 0x009a7ad8u, 0x009d08c8u}, {141u, 0x009be7a0u, 0x009b9818u}, {165u, 0x009a1d28u, 0x009ac0d8u},
    {166u, 0x009b9968u, 0x009ac0d8u}, {167u, 0x009c6bf8u, 0x009e9960u}, {129u, 0x009ca488u, 0x009d9948u},
    {130u, 0x009c99d8u, 0x009cf7f0u}, {131u, 0x009d5408u, 0x009cf7f0u}, {133u, 0x009aee08u, 0x009d3e08u},
    {134u, 0x009d4850u, 0x009d3e08u}, {135u, 0x009b1690u, 0x009d3e08u}, {132u, 0x009adba0u, 0x009e5750u},
    {140u, 0x009e64d8u, 0x009d16e0u}, {136u, 0x009e8f40u, 0x009b03f0u}, {137u, 0x0099e280u, 0x009b03f0u},
    {138u, 0x009c9230u, 0x009bd588u}, {139u, 0x009e03b8u, 0x009bd588u}, {142u, 0x009bf508u, 0x009cddb8u},
    {143u, 0x009e2498u, 0x009d1448u}, {144u, 0x009cd130u, 0x009e7ed0u}, {145u, 0x009c2f60u, 0x009cc808u},
    {148u, 0x009baa00u, 0x009b8ca0u}, {149u, 0x009b5b18u, 0x0099cf00u}, {146u, 0x009b7170u, 0x0099dbd8u},
    {147u, 0x009b0030u, 0x0099c948u}, {150u, 0x009b5690u, 0x009aab20u}, {151u, 0x009bef58u, 0x009bb480u},
    {153u, 0x009d2dd8u, 0x009b6a78u}, {152u, 0x009d2dd8u, 0x009cbfb8u}, {158u, 0x009c5f68u, 0x009c7d08u},
    {154u, 0x009c0548u, 0x009e7218u}, {155u, 0x009e93f0u, 0x009c8c18u}, {156u, 0x009df668u, 0x009ce190u},
    {157u, 0x009a4ab0u, 0x009b7500u}, {159u, 0x0099fa90u, 0x009e12a0u}, {160u, 0x009ba1b8u, 0x009e7730u},
    {161u, 0x009ea710u, 0x009b25f8u}, {162u, 0x009ddb70u, 0x009ebfc0u}, {163u, 0x009d9690u, 0x009d92b8u},
    {164u, 0x009b45f0u, 0x009d0f98u}, {168u, 0x009a25d0u, 0x009d9fc8u}, {169u, 0x009e3f18u, 0x009e10c0u},
    {170u, 0x009d1bf8u, 0x009d8b10u}, {171u, 0x009cb6c0u, 0x009b0b88u}, {172u, 0x009c6410u, 0x009ec8a8u},
    {173u, 0x009e2230u, 0x009e2858u}, {174u, 0x009e7c40u, 0x009b0eb0u}, {175u, 0x009d1e48u, 0x009a5fa8u},
    {177u, 0x009e89b8u, 0x009bbf78u}, {176u, 0x009c9708u, 0x009dc688u}, {178u, 0x009c9708u, 0x009d0318u},
    {179u, 0x009e89b8u, 0x009bd0b8u}, {180u, 0x009c8360u, 0x009c2728u}, {181u, 0x009d21c0u, 0x009c2728u},
    {182u, 0x009bdd90u, 0x009c4090u}, {183u, 0x009b6610u, 0x009af7e0u}, {109u, 0x009d3cb0u, 0x0099a5b8u},
    {110u, 0x009d3cb0u, 0x0099ffe0u}, {184u, 0x009ce860u, 0x009acf68u}, {185u, 0x009bc4a0u, 0x009b0dc0u},
    {188u, 0x0099f918u, 0x009d64d0u}, {189u, 0x009de5e0u, 0x009def30u}, {190u, 0x009a0a38u, 0x009def30u},
    {191u, 0x009be1d8u, 0x009d63c8u}, {192u, 0x009e2ee8u, 0x009bf3e0u}, {193u, 0x009a43f0u, 0x009a49e0u},
    {194u, 0x009a85e0u, 0x009a49e0u}, {195u, 0x009cda90u, 0x009b3b20u}, {196u, 0x009cda90u, 0x009c17e8u},
    {197u, 0x009cda90u, 0x009d06f8u}, {198u, 0x009cda90u, 0x009ced58u}, {199u, 0x009cda90u, 0x009a9070u},
    {200u, 0x009be0e0u, 0x009ab5f0u}, {201u, 0x009cf4e0u, 0x009ab5f0u}, {186u, 0x009d1838u, 0x009baf88u},
    {187u, 0x009b4f10u, 0x009c89d0u}, {204u, 0x009d7498u, 0x009af3d0u}, {205u, 0x009d83c8u, 0x009a5d68u},
    {206u, 0x009a45b0u, 0x009af3d0u}, {207u, 0x009e4948u, 0x009a5d68u}, {208u, 0x009a3708u, 0x009bff18u},
    {209u, 0x009ab678u, 0x009bff18u}, {210u, 0x0099e088u, 0x009a2a20u}, {211u, 0x009a3ac0u, 0x009b2278u},
    {212u, 0x009e5e50u, 0x009b2278u}, {213u, 0x009a4e98u, 0x009b9250u}, {214u, 0x009b5370u, 0x009a1a70u},
};

} // namespace

const ShaderSetupDescriptor* get_shader_setup_descriptor(std::size_t call_index) {
    if (call_index >= kShaderSetupCount) {
        return nullptr;
    }
    return &kShaderSetupTable[call_index];
}

bool setup_shaders(ShaderManager& manager, const ShaderSetupHooks& hooks) {
    bool any_failed = false;

    for (std::size_t i = 0; i < kShaderSetupCount; ++i) {
        const ShaderSetupDescriptor& desc = kShaderSetupTable[i];
        ShaderRecord& record = manager.shaders[desc.slot_index];
        bool ok = false;
        if (hooks.create_pair_override != nullptr) {
            ok = hooks.create_pair_override(record,
                                            desc.slot_index,
                                            desc.vertex_bytecode_va,
                                            desc.pixel_bytecode_va,
                                            hooks.user_data);
        } else {
            const void* const vs = (hooks.resolve_bytecode != nullptr)
                                       ? hooks.resolve_bytecode(desc.vertex_bytecode_va, hooks.user_data)
                                       : nullptr;
            const void* const ps = (hooks.resolve_bytecode != nullptr)
                                       ? hooks.resolve_bytecode(desc.pixel_bytecode_va, hooks.user_data)
                                       : nullptr;
            ok = create_shader_pair(record, hooks.device, vs, ps, hooks.pair_hooks);
        }
        if (!ok) {
            any_failed = true;
        }
    }

    if (!any_failed) {
        if (hooks.finalize_shaders != nullptr) {
            hooks.finalize_shaders(manager, hooks.user_data);
        } else {
            finalize_shaders(manager, hooks.finalize_hooks);
        }
        return true;
    }

    if (hooks.release_manager_override != nullptr) {
        hooks.release_manager_override(manager, hooks.user_data);
    } else {
        release_shader_manager(manager, hooks.release_hooks);
    }
    return false;
}

void run_application_frame(ApplicationFrameState& state,
                           const ApplicationFrameHooks& hooks) {
    if (state.shutting_down_ba0 != 0u) {
        return;
    }

    auto signal_event = [&](void* event_handle) {
        if (hooks.set_event != nullptr) {
            hooks.set_event(event_handle, hooks.user_data);
        }
    };

    auto finish_frame_and_signal = [&](bool mark_done) {
        if (mark_done) {
            const std::uint32_t done_idx = state.active_buffer_index_488;
            if (done_idx < 2u) {
                state.frame_done_454[done_idx] = 1u;
            }
        }
        const std::uint32_t cur_idx = state.active_buffer_index_488;
        void* const done_event = (cur_idx < 2u) ? state.frame_done_events_460[cur_idx] : nullptr;
        const std::uint32_t next_idx = cur_idx + 1u;
        state.active_buffer_index_488 = (next_idx < 2u) ? next_idx : 0u;
        signal_event(done_event);
    };

    auto query_counter = [&]() -> std::int64_t {
        std::int64_t value = 0;
        if (hooks.query_performance_counter != nullptr) {
            hooks.query_performance_counter(&value, hooks.user_data);
        }
        return value;
    };

    auto compute_elapsed_ms = [&](std::uint32_t end_lo, std::uint32_t start_lo) -> float {
        const std::uint32_t delta_lo = end_lo - start_lo;
        const double scaled = static_cast<double>(delta_lo) / state.qpc_ticks_per_unit_c00b50;
        const std::uint32_t us = trunc_double_to_u32(scaled);
        return static_cast<float>(static_cast<double>(us)) / kFrameIntervalMsPerSecond;
    };

    {
        const std::uint32_t wait_idx = state.active_buffer_index_488;
        void* const start_event = (wait_idx < 2u) ? state.frame_start_events_458[wait_idx] : nullptr;
        if (hooks.wait_for_single_object != nullptr) {
            hooks.wait_for_single_object(start_event, kFrameWaitInfinite, hooks.user_data);
        }
    }

    if (state.pending_request_ba4 != nullptr) {
        void* const req = state.pending_request_ba4;
        std::uint8_t result = 0u;
        if (hooks.dispatch_request_4a1900 != nullptr) {
            result = hooks.dispatch_request_4a1900(state, req, hooks.user_data);
        }
        state.request_result_ba8 = result;
        const std::uint32_t idx = state.active_buffer_index_488;
        state.pending_request_ba4 = nullptr;
        void* const done_event = (idx < 2u) ? state.frame_done_events_460[idx] : nullptr;
        signal_event(done_event);
        return;
    }

    const std::uint32_t buf_idx = state.active_buffer_index_488;
    FrameWorkBuffer* const work = (buf_idx < 2u) ? state.work_buffers_468[buf_idx] : nullptr;
    if (work == nullptr) {
        finish_frame_and_signal(true);
        return;
    }

    if (work->skip_render_91 != 0u) {
        if (buf_idx < 2u) {
            state.frame_done_454[buf_idx] = 1u;
        }
        finish_frame_and_signal(false);
        return;
    }

    if (state.viewport_mode_4b8 != work->viewport_mode_92) {
        state.viewport_mode_4b8 = work->viewport_mode_92;
        if (hooks.set_viewport_size_4a22e0 != nullptr) {
            hooks.set_viewport_size_4a22e0(
                state, state.requested_width_48c, state.requested_height_490, hooks.user_data);
        }
    }

    state.flag_4b9 = work->flag_93;
    state.perf_window_ms_b7c -= state.last_frame_ms_b90;
    for (std::size_t i = 0; i < kFramePerfCounterCount; ++i) {
        FramePerfCounter& entry = state.perf_counters_ab0[i];
        if (state.perf_window_ms_b7c <= 0.0f) {
            entry.latched_peak_08 = entry.peak_0c;
            entry.peak_0c = 0u;
        }
        if (entry.current_04 > entry.peak_0c) {
            entry.peak_0c = entry.current_04;
        }
        entry.field_00 = 0u;
        entry.current_04 = 0u;
    }
    if (state.perf_window_ms_b7c <= 0.0f) {
        state.perf_window_ms_b7c = kFramePerfWindowResetMs;
    }

    state.flag_b80 = 0u;
    for (std::size_t i = 0; i < kFrameStatsZeroCount; ++i) {
        state.stats_b60[i] = 0u;
    }
    state.scratch_cursor_220 = 0u;
    state.scratch_cursor_224 = 0u;

    bool allow_device_test = true;
    if (state.device_lost_a74 != 0u) {
        const std::uint32_t fg = (hooks.get_foreground_window != nullptr)
                                     ? hooks.get_foreground_window(hooks.user_data)
                                     : 0u;
        const std::uint32_t primary_hwnd =
            (state.window_bfcc28 != nullptr) ? state.window_bfcc28->primary_window : 0u;
        const std::uint32_t secondary_hwnd =
            (state.window_bfcc28 != nullptr) ? state.window_bfcc28->secondary_window : 0u;
        if (fg != primary_hwnd && fg != secondary_hwnd) {
            allow_device_test = false;
        }
    }

    auto handle_device_lost_sleep = [&]() {
        if (state.device_lost_a74 == 0u && hooks.release_device_4a6330 != nullptr) {
            hooks.release_device_4a6330(state, hooks.user_data);
        }
        if (hooks.sleep_ms != nullptr) {
            hooks.sleep_ms(kFrameDeviceLostSleepMs, hooks.user_data);
        }
        finish_frame_and_signal(true);
    };

    if (!allow_device_test) {
        handle_device_lost_sleep();
        return;
    }

    std::int32_t hr = 0;
    if (hooks.device_test_cooperative_level != nullptr) {
        hr = hooks.device_test_cooperative_level(state.device_78, hooks.user_data);
    }
    if (hr == kD3dErrDeviceLost) {
        handle_device_lost_sleep();
        return;
    }
    if (hr == kD3dErrDeviceNotReset) {
        if (state.device_lost_a74 == 0u && hooks.release_device_4a6330 != nullptr) {
            hooks.release_device_4a6330(state, hooks.user_data);
        }
        if (hooks.device_reset != nullptr) {
            hr = hooks.device_reset(state.device_78, &state.present_params_1b8, hooks.user_data);
        } else {
            hr = 0;
        }
        if (hr < 0) {
            finish_frame_and_signal(true);
            return;
        }
        // Original deliberately ignores restore_graphics_device's boolean return value.
        if (hooks.restore_device_4a6560 != nullptr) {
            (void)hooks.restore_device_4a6560(state, hooks.user_data);
        }
    }
    if (hr < 0) {
        finish_frame_and_signal(true);
        return;
    }

    if (hooks.flush_textures_override != nullptr) {
        hooks.flush_textures_override(state.texture_manager_3a0, hooks.user_data);
    } else {
        flush_texture_resource_manager(state.texture_manager_3a0, hooks.texture_flush_hooks);
    }

    const float offset_x = static_cast<float>(state.viewport_x_49c);
    const float offset_y = static_cast<float>(state.viewport_y_4a0);
    if (work->view_records_begin_00 != nullptr &&
        work->view_records_end_04 > work->view_records_begin_00) {
        const std::size_t rec_count =
            static_cast<std::size_t>(work->view_records_end_04 - work->view_records_begin_00);
        for (std::size_t i = 0; i < rec_count; ++i) {
            FrameViewRecord* const rec = work->view_records_begin_00[i];
            if (rec == nullptr) {
                continue;
            }
            if (rec->mode_5dc == 0u) {
                rec->x_78 += offset_x;
                rec->y_7c += offset_y;
                rec->right_80 += offset_x;
                rec->bottom_84 += offset_y;
                rec->clip_5bc[0] += offset_x;
                rec->clip_5bc[1] += offset_x;
                rec->clip_5bc[2] += offset_y;
                rec->clip_5bc[3] += offset_y;
            } else if (rec->mode_5dc == 3u) {
                float scale = kFrameMode3DefaultScale;
                if (rec->target_id_5d4 >= 0 && rec->target_id_5d4 < 12 &&
                    state.manager_bfcd0c != nullptr) {
                    const GraphicsSlot16Vector& vec = state.manager_bfcd0c->records_1c0;
                    const std::uint32_t slot_idx =
                        state.manager_bfcd0c->sentinel_1cc[rec->target_id_5d4];
                    const std::ptrdiff_t byte_span = vec.end - vec.begin;
                    const std::uint32_t elem_count = static_cast<std::uint32_t>(byte_span >> 4);
                    if (vec.begin != nullptr && slot_idx < elem_count) {
                        // Original: movss xmm2, DWORD PTR [eax + edx*16 + 0x1c]
                        std::memcpy(&scale,
                                    vec.begin + static_cast<std::size_t>(slot_idx) * 16u + 0x1cu,
                                    sizeof(float));
                    }
                }
                rec->x_78 *= scale;
                rec->y_7c *= scale;
                rec->width_88 *= scale;
                rec->height_8c *= scale;
                rec->right_80 = (rec->width_88 + rec->x_78) - kFrameMode3DefaultScale;
                rec->bottom_84 = (rec->height_8c + rec->y_7c) - kFrameMode3DefaultScale;
                for (std::size_t c = 0; c < 4u; ++c) {
                    rec->clip_5bc[c] *= scale;
                }
            }
        }
    }

    state.frame_ticks_4c8 = work->frame_ticks_80;
    const float ticks_f = static_cast<float>(static_cast<double>(work->frame_ticks_80));
    state.elapsed_time_4cc +=
        ticks_f * state.frame_interval_ms_4b4 * hooks.rodata.tick_scale_a0644c;

    {
        const std::uint32_t q_idx = state.active_buffer_index_488;
        if (q_idx < 2u && state.queries_470[q_idx][0] != nullptr) {
            if (hooks.query_issue != nullptr) {
                hooks.query_issue(state.queries_470[q_idx][0], 1u, hooks.user_data);
                const std::uint32_t q_idx2 = state.active_buffer_index_488;
                if (q_idx2 < 2u) {
                    hooks.query_issue(state.queries_470[q_idx2][2], 1u, hooks.user_data);
                }
            }
        }
    }

    if (work->flag_98 != 0u || work->flag_99 != 0u) {
        state.flag_00 = 1u;
        state.flag_02 = work->flag_99;
    }
    if (work->flag_9a != 0u && hooks.on_flag_9a_4adf00 != nullptr) {
        hooks.on_flag_9a_4adf00(
            state, state.viewport_width_494, state.viewport_height_498, hooks.user_data);
    }
    if (work->flag_1a4 != 0u && hooks.on_flag_1a4_4b0840 != nullptr) {
        hooks.on_flag_1a4_4b0840(state, hooks.user_data);
    }

    std::uint32_t pass_count = 1u;
    if (state.secondary_width_254 != 0u && state.secondary_height_258 != 0u) {
        pass_count = 2u;
    }

    std::uint32_t saved_record28_count = 0u;
    std::uint32_t saved_record44_count = 0u;

    for (std::uint32_t pass = 0u; pass < pass_count; ++pass) {
        (void)query_counter();
        const std::int64_t qpc_pass_start = query_counter();

        const std::uint32_t cur_rec28_count =
            (work->records28_24.begin != nullptr && work->records28_24.end >= work->records28_24.begin)
                ? static_cast<std::uint32_t>(work->records28_24.end - work->records28_24.begin)
                : 0u;
        const std::uint32_t cur_rec44_count =
            (work->records44_30.begin != nullptr && work->records44_30.end >= work->records44_30.begin)
                ? static_cast<std::uint32_t>(work->records44_30.end - work->records44_30.begin)
                : 0u;

        if (pass == 0u) {
            saved_record28_count = cur_rec28_count;
            saved_record44_count = cur_rec44_count;
        } else {
            if (cur_rec28_count > saved_record28_count) {
                Record28* erased_pos = nullptr;
                erase_record28_range(work->records28_24,
                                     &erased_pos,
                                     work->records28_24.begin + saved_record28_count,
                                     work->records28_24.end);
            }
            if (cur_rec44_count > saved_record44_count) {
                Record44* const first = work->records44_30.begin + saved_record44_count;
                if (first == work->records44_30.begin) {
                    work->records44_30.end = work->records44_30.begin;
                } else if (first != work->records44_30.end) {
                    work->records44_30.end =
                        copy_record44_range(work->records44_30.end, work->records44_30.end, first);
                }
            }
        }

        state.backbuffer_surface_41c = nullptr;
        if (hooks.device_get_render_target != nullptr) {
            hooks.device_get_render_target(
                state.device_78, 0u, &state.backbuffer_surface_41c, hooks.user_data);
        }

        const bool rt_overridden =
            (hooks.prepare_render_target_4a4f30 != nullptr)
                ? hooks.prepare_render_target_4a4f30(state, hooks.user_data)
                : false;
        if (!rt_overridden) {
            ComResource* const colour_rt =
                (state.colour_target_index_450 < 2u)
                    ? state.colour_surfaces_428[state.colour_target_index_450]
                    : nullptr;
            if (hooks.device_set_render_target != nullptr) {
                hooks.device_set_render_target(state.device_78, 0u, colour_rt, hooks.user_data);
            } else if (state.device_78 != nullptr && state.device_78->vtable != nullptr &&
                       state.device_78->vtable->set_render_target != nullptr) {
                state.device_78->vtable->set_render_target(state.device_78, 0u, colour_rt);
            }
            if (state.depth_surface_430 != nullptr) {
                if (hooks.device_set_depth_stencil_surface != nullptr) {
                    hooks.device_set_depth_stencil_surface(
                        state.device_78, state.depth_surface_430, hooks.user_data);
                } else if (state.device_78 != nullptr && state.device_78->vtable != nullptr &&
                           state.device_78->vtable->set_depth_stencil_surface != nullptr) {
                    state.device_78->vtable->set_depth_stencil_surface(
                        state.device_78, state.depth_surface_430);
                }
            }
        }

        const std::uint32_t clear_flags =
            (state.has_stencil_208 != 0u) ? kFrameClearTargetZStencil : kFrameClearTargetZ;
        if (hooks.device_clear != nullptr) {
            hooks.device_clear(state.device_78,
                               0u,
                               nullptr,
                               clear_flags,
                               work->clear_colors_74[pass],
                               1.0f,
                               0u,
                               hooks.user_data);
        }
        if (hooks.device_begin_scene != nullptr) {
            hooks.device_begin_scene(state.device_78, hooks.user_data);
        }
        if (hooks.render_pass_stage1_4a7a50 != nullptr) {
            hooks.render_pass_stage1_4a7a50(state, pass, hooks.user_data);
        }
        if (hooks.render_pass_stage2_4a6760 != nullptr) {
            hooks.render_pass_stage2_4a6760(state, pass, 1u, hooks.user_data);
        }

        DeviceViewport local_vp{};
        local_vp.x = static_cast<std::uint32_t>(state.viewport_x_49c);
        local_vp.y = static_cast<std::uint32_t>(state.viewport_y_4a0);
        local_vp.width = state.viewport_width_494;
        local_vp.height = state.viewport_height_498;
        local_vp.min_depth = 0.0f;
        local_vp.max_depth = 1.0f;

        const DeviceViewport* const selected_vp =
            (state.use_custom_viewport_01 != 0u &&
             state.viewport_width_494 == state.requested_width_48c &&
             state.viewport_height_498 == state.requested_height_490)
                ? &state.custom_viewport_1c
                : &local_vp;
        if (hooks.device_set_viewport != nullptr) {
            hooks.device_set_viewport(state.device_78, selected_vp, hooks.user_data);
        } else if (state.device_78 != nullptr && state.device_78->vtable != nullptr &&
                   state.device_78->vtable->set_viewport != nullptr) {
            state.device_78->vtable->set_viewport(state.device_78, selected_vp);
        }

        std::uint32_t post_arg_a = 0u;
        std::uint32_t post_arg_b = 0u;
        if ((work->post_flags_84 & 0x10u) != 0u) {
            if (hooks.prepare_post_4b53c0 != nullptr) {
                post_arg_a = hooks.prepare_post_4b53c0(hooks.user_data);
            }
            post_arg_b = state.global_bfcc08;
        }

        const std::int64_t qpc_pass_mid = query_counter();
        state.cpu_pass_ms_b98 = compute_elapsed_ms(
            static_cast<std::uint32_t>(static_cast<std::uint64_t>(qpc_pass_mid)),
            static_cast<std::uint32_t>(static_cast<std::uint64_t>(qpc_pass_start)));

        if (work->post_flags_84 != 0u && hooks.render_post_4abe30 != nullptr) {
            hooks.render_post_4abe30(
                state, pass, work->post_flags_84, post_arg_a, post_arg_b, hooks.user_data);
        }
        if (hooks.render_stage3_4ab9e0 != nullptr) {
            hooks.render_stage3_4ab9e0(state, pass, 1u, hooks.user_data);
        }
        if (hooks.render_stage4_4aaa50 != nullptr) {
            hooks.render_stage4_4aaa50(state, hooks.user_data);
        }
        if (hooks.render_stage5_4aa2f0 != nullptr) {
            hooks.render_stage5_4aa2f0(state, hooks.user_data);
        }
        if (hooks.device_end_scene != nullptr) {
            hooks.device_end_scene(state.device_78, hooks.user_data);
        }

        if (state.cached_stream_stride_a6c != 0u || state.cached_stream_vb_a68 != 0u) {
            state.cached_stream_vb_a68 = 0u;
            state.cached_stream_stride_a6c = 0u;
            if (hooks.device_set_stream_source != nullptr) {
                hooks.device_set_stream_source(
                    state.device_78, 0u, nullptr, 0u, 0u, hooks.user_data);
            }
        }
        if (state.cached_indices_a70 != 0u) {
            state.cached_indices_a70 = 0u;
            if (hooks.device_set_indices != nullptr) {
                hooks.device_set_indices(state.device_78, nullptr, hooks.user_data);
            }
        }
        if (state.cached_vdecl_a64 != 0u) {
            state.cached_vdecl_a64 = 0u;
            if (hooks.device_set_vertex_declaration != nullptr) {
                hooks.device_set_vertex_declaration(
                    state.device_78, state.default_vdecl_298, hooks.user_data);
            }
        }

        if (pass == 0u) {
            const std::uint32_t q_idx = state.active_buffer_index_488;
            if (q_idx < 2u && state.queries_470[q_idx][1] != nullptr &&
                hooks.query_issue != nullptr) {
                hooks.query_issue(state.queries_470[q_idx][1], 1u, hooks.user_data);
            }
            if (hooks.finish_primary_pass_4a4fb0 != nullptr) {
                hooks.finish_primary_pass_4a4fb0(state, hooks.user_data);
            }
            if (hooks.device_present != nullptr) {
                hooks.device_present(
                    state.device_78, nullptr, nullptr, 0u, nullptr, hooks.user_data);
            } else if (state.device_78 != nullptr && state.device_78->vtable != nullptr &&
                       state.device_78->vtable->present != nullptr) {
                state.device_78->vtable->present(
                    state.device_78, nullptr, nullptr, nullptr, nullptr);
            }
        } else {
            const FramePresentRect src_rect{
                0,
                0,
                static_cast<std::int32_t>(state.secondary_width_254),
                static_cast<std::int32_t>(state.secondary_height_258),
            };
            const std::uint32_t sec_hwnd =
                (state.window_bfcc28 != nullptr) ? state.window_bfcc28->secondary_window : 0u;
            if (hooks.device_present != nullptr) {
                hooks.device_present(
                    state.device_78, &src_rect, nullptr, sec_hwnd, nullptr, hooks.user_data);
            } else if (state.device_78 != nullptr && state.device_78->vtable != nullptr &&
                       state.device_78->vtable->present != nullptr) {
                state.device_78->vtable->present(
                    state.device_78,
                    &src_rect,
                    nullptr,
                    reinterpret_cast<void*>(static_cast<std::uintptr_t>(sec_hwnd)),
                    nullptr);
            }
        }

        state.field_a9c = 0u;
        state.field_aa0 = 0u;
        state.field_aa8 = state.field_aa4;
    }

    const std::uint32_t frame_num = ++state.frame_counter_4c4;
    {
        const std::uint32_t prev_idx = state.active_buffer_index_488 ^ 1u;
        if (prev_idx < 2u && state.queries_470[prev_idx][0] != nullptr && frame_num > 1u &&
            hooks.query_get_data != nullptr) {
            std::uint64_t t_start = 0u;
            std::uint64_t t_end = 0u;
            std::uint64_t freq = 0u;
            if (hooks.query_get_data(
                    state.queries_470[prev_idx][0], &t_start, 8u, 0u, hooks.user_data) == 0) {
                const std::uint32_t prev_idx2 = state.active_buffer_index_488 ^ 1u;
                if (prev_idx2 < 2u && state.queries_470[prev_idx2][1] != nullptr &&
                    hooks.query_get_data(
                        state.queries_470[prev_idx2][1], &t_end, 8u, 0u, hooks.user_data) == 0) {
                    const std::uint32_t prev_idx3 = state.active_buffer_index_488 ^ 1u;
                    if (prev_idx3 < 2u && state.queries_470[prev_idx3][2] != nullptr &&
                        hooks.query_get_data(
                            state.queries_470[prev_idx3][2], &freq, 8u, 0u, hooks.user_data) == 0) {
                        const std::uint64_t diff = t_end - t_start;
                        const float diff_f = static_cast<float>(static_cast<double>(diff));
                        const float freq_f = static_cast<float>(static_cast<double>(freq));
                        state.gpu_frame_ms_b94 = (diff_f / freq_f) * kFrameIntervalMsPerSecond;
                    }
                }
            }
        }
    }

    std::int64_t qpc_now = query_counter();
    std::uint32_t now_lo = static_cast<std::uint32_t>(static_cast<std::uint64_t>(qpc_now));
    float elapsed_ms = compute_elapsed_ms(now_lo, state.last_frame_qpc_lo_4c0);

    const double ceil_frames =
        std::ceil(static_cast<double>(elapsed_ms / state.frame_interval_ms_4b4));
    float target_ms = state.frame_interval_ms_4b4 * static_cast<float>(ceil_frames);
    if (elapsed_ms < state.frame_interval_ms_4b4 * hooks.rodata.min_interval_scale_a06564) {
        target_ms = state.frame_interval_ms_4b4;
    }

    if (state.flag_a5c != 0u && state.flag_a5d != 0u) {
        const std::uint32_t cur_idx = state.active_buffer_index_488;
        FrameWorkBuffer* const cur_work =
            (cur_idx < 2u) ? state.work_buffers_468[cur_idx] : nullptr;
        if (cur_work != nullptr && cur_work->flag_90 == 0u) {
            const float double_interval =
                state.frame_interval_ms_4b4 * kFrameDoubleIntervalMultiplier;
            if (target_ms < double_interval) {
                target_ms = double_interval;
            }
        }
    }

    if (elapsed_ms < target_ms) {
        do {
            if ((target_ms - elapsed_ms) > kFrameSleepRemainingThresholdMs &&
                hooks.sleep_ms != nullptr) {
                hooks.sleep_ms(1u, hooks.user_data);
            }
            qpc_now = query_counter();
            now_lo = static_cast<std::uint32_t>(static_cast<std::uint64_t>(qpc_now));
            elapsed_ms = compute_elapsed_ms(now_lo, state.last_frame_qpc_lo_4c0);
        } while (elapsed_ms < target_ms);
    }

    const std::uint32_t steps = trunc_float_to_u32(elapsed_ms / state.frame_interval_ms_4b4);
    {
        const std::uint32_t step_idx = state.active_buffer_index_488;
        if (step_idx < 2u) {
            state.frame_steps_4d0[step_idx] = steps;
        }
    }
    state.last_frame_steps_4d8 = steps;
    state.last_frame_qpc_lo_4c0 = now_lo;
    state.last_frame_ms_b90 = elapsed_ms;

    if (elapsed_ms > state.frame_interval_ms_4b4) {
        std::int64_t qpf = 0;
        if (hooks.query_performance_frequency != nullptr) {
            hooks.query_performance_frequency(&qpf, hooks.user_data);
        }
        const float rem_f = static_cast<float>(std::fmod(
            static_cast<double>(elapsed_ms), static_cast<double>(state.frame_interval_ms_4b4)));
        const double ticks_adj =
            (static_cast<double>(qpf) / hooks.rodata.qpf_divisor_a06700) *
            static_cast<double>(rem_f);
        state.last_frame_qpc_lo_4c0 -= trunc_double_to_u32(ticks_adj);
    }

    const float new_accum = elapsed_ms + state.fps_accum_ms_b84;
    const std::uint32_t new_count = state.fps_frame_count_b88 + 1u;
    state.fps_frame_count_b88 = new_count;
    state.fps_accum_ms_b84 = new_accum;
    if (new_accum >= kFrameIntervalMsPerSecond) {
        const float avg_ms =
            new_accum / static_cast<float>(static_cast<std::int32_t>(new_count));
        state.fps_accum_ms_b84 = 0.0f;
        state.fps_frame_count_b88 = 0u;
        state.fps_b8c = kFrameIntervalMsPerSecond / avg_ms;
    }

    finish_frame_and_signal(true);
}

// ---------------------------------------------------------------------------
// Consolidated Shader Common Parameters & Shader Finalize (2)
// ---------------------------------------------------------------------------

namespace {

struct CommonParamSpec {
    bool is_pixel;
    std::size_t handle_index;
    const char* name;
};

// Exact order from Decomp/native/shader_common_parameters.S (VA 0x542230..0x542335).
const CommonParamSpec kShaderCommonParamSpecs[kShaderCommonParameterCount] = {
    {false,  0u, "g_repositionParams"},
    {true,   1u, "g_repositionParams"},
    {true,   2u, "gFogParams"},
    {true,   3u, "gFogColour"},
    {true,   4u, "gFogHeightParams"},
    {true,   6u, "alphaValue"},
    {true,   7u, "g_specularScale"},
    {true,   8u, "g_specularPower"},
    {true,   9u, "g_ambientColor"},
    {true,  10u, "g_diffuseColor"},
    {true,  11u, "g_specularColor"},
    {false,  5u, "shadowMapPos"},
    {true,  12u, "maskColor"},
    {true,  13u, "shadowColor"},
    {false, 14u, "skinMatrixArray"},
    {false, 15u, "g_morphAmounts"},
};

// Exact 256-entry shader allocation/construction table from
// Decomp/native/shader_finalize.S (VA 0x530200..0x535408).
const ShaderFinalizeDescriptor kShaderFinalizeDescriptors[kShaderFinalizeCount] = {
    {ShaderFinalizeEntryKind::kDirectCtor, 0x15cu,   1u, 0x0052ca50u, 1u, 0xffu, {0u, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x15cu,   2u, 0x0052ca50u, 1u, 0xffu, {1u, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x15cu,   3u, 0x0052ca50u, 1u, 0xffu, {2u, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x15cu,   4u, 0x0052ca50u, 1u, 0xffu, {3u, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x15cu,   5u, 0x0052ca50u, 1u, 0xffu, {4u, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x15cu,   6u, 0x0052ca50u, 1u, 0xffu, {5u, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0c4u,   7u, 0x005675a0u, 1u, 0xffu, {0u, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0c4u,   8u, 0x005675a0u, 1u, 0xffu, {3u, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0c4u,   9u, 0x005675a0u, 1u, 0xffu, {10u, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0c4u,  10u, 0x005675a0u, 1u, 0xffu, {11u, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0fcu, 120u, 0x00579860u, 3u, 0xffu, {12u, 0x9fea4cu, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0c4u, 121u, 0x005675a0u, 1u, 0xffu, {14u, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0c4u, 122u, 0x005675a0u, 1u, 0xffu, {15u, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0c4u, 123u, 0x005675a0u, 1u, 0xffu, {0x10u, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0c4u, 124u, 0x005675a0u, 1u, 0xffu, {13u, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0c4u,  11u, 0x005675a0u, 1u, 0xffu, {0x11u, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x138u, 243u, 0x0057dbf0u, 1u, 0xffu, {0x12u, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x138u, 244u, 0x0057dbf0u, 1u, 0xffu, {0x13u, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x138u, 245u, 0x0057dbf0u, 1u, 0xffu, {0x14u, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x138u, 246u, 0x0057dbf0u, 1u, 0xffu, {0x16u, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x138u, 248u, 0x0057dbf0u, 1u, 0xffu, {0x17u, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x138u, 249u, 0x0057dbf0u, 1u, 0xffu, {0x18u, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x138u, 247u, 0x0057dbf0u, 1u, 0xffu, {0x15u, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x138u, 250u, 0x0057dbf0u, 1u, 0xffu, {0x19u, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x138u, 251u, 0x0057dbf0u, 1u, 0xffu, {0x1au, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x138u, 254u, 0x0057dbf0u, 1u, 0xffu, {0x1du, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x138u, 255u, 0x0057dbf0u, 1u, 0xffu, {0x1eu, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x138u, 256u, 0x0057dbf0u, 1u, 0xffu, {0x1fu, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x138u, 258u, 0x0057dbf0u, 1u, 0xffu, {0x21u, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x138u, 259u, 0x0057dbf0u, 1u, 0xffu, {0x22u, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x138u, 260u, 0x0057dbf0u, 1u, 0xffu, {0x23u, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x138u, 261u, 0x0057dbf0u, 1u, 0xffu, {0x24u, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x138u, 262u, 0x0057dbf0u, 1u, 0xffu, {0x25u, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x138u, 263u, 0x0057dbf0u, 1u, 0xffu, {0x26u, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x138u, 264u, 0x0057dbf0u, 1u, 0xffu, {0x27u, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x138u, 265u, 0x0057dbf0u, 1u, 0xffu, {0x28u, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x138u, 266u, 0x0057dbf0u, 1u, 0xffu, {0x29u, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x138u, 267u, 0x0057dbf0u, 1u, 0xffu, {0x2au, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x138u, 268u, 0x0057dbf0u, 1u, 0xffu, {0x2bu, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x138u, 269u, 0x0057dbf0u, 1u, 0xffu, {0x2cu, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x138u, 270u, 0x0057dbf0u, 1u, 0xffu, {0x2du, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x138u, 271u, 0x0057dbf0u, 1u, 0xffu, {0x34u, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x138u, 272u, 0x0057dbf0u, 1u, 0xffu, {0x35u, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0c4u, 273u, 0x005675a0u, 1u, 0xffu, {0x2eu, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0c4u, 274u, 0x005675a0u, 1u, 0xffu, {0x2fu, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x138u, 275u, 0x0057dbf0u, 1u, 0xffu, {0x30u, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x138u, 276u, 0x0057dbf0u, 1u, 0xffu, {0x31u, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x138u, 277u, 0x0057dbf0u, 1u, 0xffu, {0x32u, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x138u, 278u, 0x0057dbf0u, 1u, 0xffu, {0x33u, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x15cu, 279u, 0x0052ca50u, 1u, 0xffu, {0x36u, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kInlineRearView, 0x05cu,  14u, 0x00000000u, 1u, 0xffu, {109u, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kInlineRearView, 0x05cu,  15u, 0x00000000u, 1u, 0xffu, {110u, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x15cu,  16u, 0x0052ca50u, 1u, 0xffu, {6u, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x15cu,  17u, 0x0052ca50u, 1u, 0xffu, {7u, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x15cu,  19u, 0x0052ca50u, 1u, 0xffu, {8u, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x15cu,  18u, 0x0052ca50u, 1u, 0xffu, {9u, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x088u, 242u, 0x005794f0u, 0u, 0xffu, {0u, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0acu,  20u, 0x00577f00u, 2u, 0xffu, {0xbdu, 0x9fea34u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0acu,  21u, 0x00577f00u, 2u, 0xffu, {0xbeu, 0x9fe9a8u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0acu,  22u, 0x00577f00u, 2u, 0xffu, {0xbfu, 0x9fe980u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0acu,  23u, 0x00577f00u, 2u, 0xffu, {0xc0u, 0x9fe9f0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0acu,  24u, 0x00577f00u, 2u, 0xffu, {0xc1u, 0x9fe9ccu, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0acu,  25u, 0x00577f00u, 2u, 0xffu, {0xc2u, 0x9feb04u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0acu,  26u, 0x00577f00u, 2u, 0xffu, {0xc3u, 0x9fead8u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0acu,  27u, 0x00577f00u, 2u, 0xffu, {0xc4u, 0x9feb60u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0acu,  28u, 0x00577f00u, 2u, 0xffu, {0xc5u, 0x9feb34u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0acu,  29u, 0x00577f00u, 2u, 0xffu, {0xc6u, 0x9fea94u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0acu,  30u, 0x00577f00u, 2u, 0xffu, {0xc7u, 0x9fea68u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x1fcu,  31u, 0x00581e40u, 5u, 0xffu, {0xc8u, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x1fcu,  32u, 0x00581e40u, 5u, 0xffu, {0xc9u, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x1fcu, 230u, 0x00581e40u, 5u, 0xffu, {0xd7u, 0u, 0u, 0x9feaccu, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x1fcu, 231u, 0x00581e40u, 5u, 0xffu, {0xd8u, 0u, 0u, 0x9feac0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x1fcu, 232u, 0x00581e40u, 5u, 0xffu, {0xd9u, 0u, 1u, 0x9fec0cu, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x1fcu, 233u, 0x00581e40u, 5u, 0xffu, {0xdau, 0u, 0u, 0x9febfcu, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x1fcu, 234u, 0x00581e40u, 5u, 0xffu, {0xdbu, 0u, 0u, 0x9fec30u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x1fcu, 235u, 0x00581e40u, 5u, 0xffu, {0xdcu, 0u, 0u, 0x9fec18u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x1fcu, 236u, 0x00581e40u, 5u, 0xffu, {0xddu, 0u, 0u, 0x9feba4u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x1fcu, 237u, 0x00581e40u, 5u, 0xffu, {0xdeu, 0u, 0u, 0x9feb8cu, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x1fcu, 238u, 0x00581e40u, 5u, 0xffu, {0xdeu, 0u, 1u, 0x9feb8cu, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x1fcu, 239u, 0x00581e40u, 5u, 0xffu, {0xdfu, 0u, 0u, 0x9febe4u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x1a4u, 240u, 0x005788c0u, 1u, 0x00u, {0u, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x1fcu, 228u, 0x00581e40u, 5u, 0xffu, {0xcau, 0u, 0u, 0x9febc0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x1fcu, 229u, 0x00581e40u, 5u, 0xffu, {0xcbu, 0u, 0u, 0x9fed3cu, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x1fcu, 226u, 0x00581e40u, 5u, 0xffu, {0xb8u, 0u, 0u, 0x9fed18u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x1fcu, 227u, 0x00581e40u, 5u, 0xffu, {0xb9u, 0u, 0u, 0x9fed94u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x1fcu,  12u, 0x00581e40u, 5u, 0xffu, {0x37u, 0u, 0u, 0x9fed70u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x1fcu,  13u, 0x00581e40u, 5u, 0xffu, {0x38u, 0u, 0u, 0x9fec78u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x1fcu,  33u, 0x00581e40u, 5u, 0xffu, {0x39u, 0u, 0u, 0x9fec44u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x1fcu,  34u, 0x00581e40u, 5u, 0xffu, {0x3au, 0u, 0u, 0x9fecd8u, 1u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x1fcu,  36u, 0x00581e40u, 5u, 0xffu, {0x3cu, 0u, 0u, 0x9feca0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x1fcu,  37u, 0x00581e40u, 5u, 0xffu, {0x3cu, 1u, 0u, 0x9feca0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x1fcu,  38u, 0x00581e40u, 5u, 0xffu, {0x3du, 0u, 0u, 0x9fef58u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x1fcu,  39u, 0x00581e40u, 5u, 0xffu, {0x3eu, 0u, 0u, 0x9fef08u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x1fcu,  40u, 0x00581e40u, 5u, 0xffu, {0x3fu, 0u, 0u, 0x9fefe8u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x1fcu,  41u, 0x00581e40u, 5u, 0xffu, {0x40u, 0u, 0u, 0x9fefa0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x1fcu,  42u, 0x00581e40u, 5u, 0xffu, {0x41u, 0u, 1u, 0x9fee20u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x1fcu,  43u, 0x00581e40u, 5u, 0xffu, {0x41u, 1u, 1u, 0x9fee20u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x1fcu,  44u, 0x00581e40u, 5u, 0xffu, {0x42u, 0u, 1u, 0x9fedc8u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x1fcu,  45u, 0x00581e40u, 5u, 0xffu, {0x43u, 0u, 0u, 0x9feec0u, 1u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x1fcu,  46u, 0x00581e40u, 5u, 0xffu, {0x44u, 0u, 1u, 0x9fee68u, 1u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x1fcu,  47u, 0x00581e40u, 5u, 0xffu, {0x45u, 0u, 0u, 0x9ff1c0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x1fcu,  48u, 0x00581e40u, 5u, 0xffu, {0x46u, 0u, 0u, 0x9ff168u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x1fcu,  49u, 0x00581e40u, 5u, 0xffu, {0x47u, 0u, 1u, 0x9ff270u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x1fcu,  50u, 0x00581e40u, 5u, 0xffu, {0x48u, 0u, 1u, 0x9ff208u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x1fcu,  51u, 0x00581e40u, 5u, 0xffu, {0x49u, 0u, 0u, 0x9ff080u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x1fcu,  52u, 0x00581e40u, 5u, 0xffu, {0x4au, 0u, 0u, 0x9ff038u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x1fcu,  53u, 0x00581e40u, 5u, 0xffu, {0x4bu, 0u, 0u, 0x9ff118u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x1fcu,  54u, 0x00581e40u, 5u, 0xffu, {0x4cu, 0u, 0u, 0x9ff0c0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x1fcu, 208u, 0x00581e40u, 5u, 0xffu, {0x7eu, 0u, 0u, 0x9ff378u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x1fcu, 209u, 0x00581e40u, 5u, 0xffu, {0x7fu, 0u, 0u, 0x9ff354u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x114u,  55u, 0x005789c0u, 3u, 0xffu, {0x51u, 0x9ff3acu, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x114u,  57u, 0x005789c0u, 3u, 0xffu, {0x53u, 0x9ff390u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x114u,  59u, 0x005789c0u, 3u, 0xffu, {0x54u, 0x9ff2ecu, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x114u,  56u, 0x005789c0u, 3u, 0xffu, {0x52u, 0x9ff2c8u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x114u,  58u, 0x005789c0u, 3u, 0xffu, {0x55u, 0x9ff330u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x114u,  60u, 0x005789c0u, 3u, 0xffu, {0x56u, 0x9ff310u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x114u,  64u, 0x005789c0u, 3u, 0xffu, {0x5au, 0x9ff4b8u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x114u,  65u, 0x005789c0u, 3u, 0xffu, {0x5bu, 0x9ff488u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x114u,  61u, 0x005789c0u, 3u, 0xffu, {0x57u, 0x9ff510u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x114u,  62u, 0x005789c0u, 3u, 0xffu, {0x58u, 0x9ff4e4u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x114u,  63u, 0x005789c0u, 3u, 0xffu, {0x59u, 0x9ff3f8u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x114u,  66u, 0x005789c0u, 3u, 0xffu, {0x5cu, 0x9ff3c0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x114u,  67u, 0x005789c0u, 3u, 0xffu, {0x5du, 0x9ff454u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x114u,  35u, 0x005789c0u, 3u, 0xffu, {0x3bu, 0x9ff42cu, 1u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0d0u,  68u, 0x0057d5e0u, 3u, 0xffu, {0x5eu, 0x9ff628u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0d0u,  69u, 0x0057d5e0u, 3u, 0xffu, {0x5fu, 0x9ff5fcu, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0d0u,  70u, 0x0057d5e0u, 3u, 0xffu, {0x60u, 0x9ff678u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0d0u,  71u, 0x0057d5e0u, 3u, 0xffu, {0x61u, 0x9ff640u, 1u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0d0u,  72u, 0x0057d5e0u, 3u, 0xffu, {0x62u, 0x9ff570u, 1u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0d0u,  73u, 0x0057d5e0u, 3u, 0xffu, {0x63u, 0x9ff538u, 2u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0d0u,  74u, 0x0057d5e0u, 3u, 0xffu, {0x64u, 0x9ff5d8u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0d0u,  75u, 0x0057d5e0u, 3u, 0xffu, {0x65u, 0x9ff5a8u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0d0u,  76u, 0x0057d5e0u, 3u, 0xffu, {0x66u, 0x9ff798u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0d0u,  77u, 0x0057d5e0u, 3u, 0xffu, {0x67u, 0x9ff750u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0d0u,  78u, 0x0057d5e0u, 3u, 0xffu, {0x68u, 0x9ff810u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0d0u,  79u, 0x0057d5e0u, 3u, 0xffu, {0x69u, 0x9ff7d4u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0d0u,  80u, 0x0057d5e0u, 3u, 0xffu, {0x6au, 0x9ff6d0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0d0u,  81u, 0x0057d5e0u, 3u, 0xffu, {0x6bu, 0x9ff6a0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0d0u,  82u, 0x0057d5e0u, 3u, 0xffu, {0x6cu, 0x9ff714u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x138u, 243u, 0x0057dbf0u, 1u, 0xffu, {0x12u, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x138u, 245u, 0x0057dbf0u, 1u, 0xffu, {0x14u, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x138u, 246u, 0x0057dbf0u, 1u, 0xffu, {0x16u, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x138u, 248u, 0x0057dbf0u, 1u, 0xffu, {0x17u, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x138u, 249u, 0x0057dbf0u, 1u, 0xffu, {0x18u, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x138u, 247u, 0x0057dbf0u, 1u, 0xffu, {0x15u, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x138u, 250u, 0x0057dbf0u, 1u, 0xffu, {0x19u, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x138u, 251u, 0x0057dbf0u, 1u, 0xffu, {0x1au, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x138u, 252u, 0x0057dbf0u, 1u, 0xffu, {0x1bu, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x138u, 253u, 0x0057dbf0u, 1u, 0xffu, {0x1cu, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x138u, 254u, 0x0057dbf0u, 1u, 0xffu, {0x1du, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x138u, 255u, 0x0057dbf0u, 1u, 0xffu, {0x1eu, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x138u, 256u, 0x0057dbf0u, 1u, 0xffu, {0x1fu, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x138u, 257u, 0x0057dbf0u, 1u, 0xffu, {0x20u, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x138u, 258u, 0x0057dbf0u, 1u, 0xffu, {0x21u, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x138u, 259u, 0x0057dbf0u, 1u, 0xffu, {0x22u, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x138u, 263u, 0x0057dbf0u, 1u, 0xffu, {0x26u, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x138u, 264u, 0x0057dbf0u, 1u, 0xffu, {0x27u, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x138u, 267u, 0x0057dbf0u, 1u, 0xffu, {0x2au, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x138u, 268u, 0x0057dbf0u, 1u, 0xffu, {0x2bu, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x138u, 269u, 0x0057dbf0u, 1u, 0xffu, {0x2cu, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x138u, 270u, 0x0057dbf0u, 1u, 0xffu, {0x2du, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x138u, 271u, 0x0057dbf0u, 1u, 0xffu, {0x34u, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x138u, 272u, 0x0057dbf0u, 1u, 0xffu, {0x35u, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0c4u, 273u, 0x005675a0u, 1u, 0xffu, {0x2eu, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0c4u, 274u, 0x005675a0u, 1u, 0xffu, {0x2fu, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x1fcu, 151u, 0x00581e40u, 5u, 0xffu, {0x8eu, 1u, 0u, 0x9ff70cu, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x1fcu, 152u, 0x00581e40u, 5u, 0xffu, {0xbbu, 1u, 0u, 0x9ff70cu, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0b4u,  83u, 0x00580ad0u, 2u, 0xffu, {0x6fu, 0u, 0u, 0u, 0u}, 0x00a07130u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0b4u,  84u, 0x00580ad0u, 2u, 0xffu, {0x6fu, 0u, 0u, 0u, 0u}, 0x00a07140u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0b4u,  85u, 0x00580ad0u, 2u, 0xffu, {0x6fu, 0u, 0u, 0u, 0u}, 0x00a07000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0b4u,  86u, 0x00580ad0u, 2u, 0xffu, {0x6fu, 0u, 0u, 0u, 0u}, 0x00a07150u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0b4u,  87u, 0x00580ad0u, 2u, 0xffu, {0x70u, 0u, 0u, 0u, 0u}, 0x00a07000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0b4u,  88u, 0x00580ad0u, 2u, 0xffu, {0x71u, 0u, 0u, 0u, 0u}, 0x00a07000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0a4u,  89u, 0x00580810u, 1u, 0xffu, {0x72u, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0a4u,  90u, 0x00580810u, 1u, 0xffu, {0x73u, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0a4u,  91u, 0x00580810u, 1u, 0xffu, {0x74u, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0a4u,  92u, 0x00580810u, 1u, 0xffu, {0x75u, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0a4u,  93u, 0x00580810u, 1u, 0xffu, {0x76u, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x070u,  94u, 0x00576c20u, 1u, 0xffu, {0x77u, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x070u,  95u, 0x00576c20u, 1u, 0xffu, {0x78u, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x070u,  96u, 0x00576c20u, 1u, 0xffu, {0x79u, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x070u,  97u, 0x00576c20u, 1u, 0xffu, {0x7au, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x070u,  98u, 0x00576c20u, 1u, 0xffu, {0x7bu, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x070u,  99u, 0x00576c20u, 1u, 0xffu, {0x7cu, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x070u, 100u, 0x00576c20u, 1u, 0xffu, {0x7du, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x05cu, 101u, 0x0057ffe0u, 0u, 0xffu, {0u, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x1ecu, 102u, 0x0057a600u, 2u, 0xffu, {0x81u, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x1ecu, 103u, 0x0057a600u, 2u, 0xffu, {0x82u, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kInlineCarLivery, 0x1ecu, 104u, 0x00000000u, 3u, 0xffu, {131u, 1u, 2u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kInlineCarLivery, 0x1ecu, 106u, 0x00000000u, 3u, 0xffu, {133u, 0u, 3u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kInlineCarLivery, 0x1ecu, 107u, 0x00000000u, 3u, 0xffu, {134u, 1u, 4u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kInlineCarLivery, 0x1ecu, 108u, 0x00000000u, 3u, 0xffu, {135u, 2u, 3u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kInlineCarLivery, 0x1ecu, 105u, 0x00000000u, 3u, 0xffu, {132u, 0u, 9u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x1ecu, 109u, 0x0057a600u, 2u, 0xffu, {0x88u, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x1ecu, 111u, 0x0057a600u, 2u, 0xffu, {0x8au, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x1ecu, 110u, 0x0057a600u, 2u, 0xffu, {0x89u, 1u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x1ecu, 112u, 0x0057a600u, 2u, 0xffu, {0x8bu, 1u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0b8u, 113u, 0x00580150u, 1u, 0xffu, {0u, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0b8u, 114u, 0x00580150u, 1u, 0xffu, {1u, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0b8u, 115u, 0x00580150u, 1u, 0xffu, {2u, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0b8u, 116u, 0x00580150u, 1u, 0xffu, {3u, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0b8u, 117u, 0x00578350u, 2u, 0xffu, {0u, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0b8u, 118u, 0x00578350u, 2u, 0xffu, {1u, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0b8u, 119u, 0x00578350u, 2u, 0xffu, {1u, 1u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0a4u, 125u, 0x00576f00u, 1u, 0xffu, {0u, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0a4u, 126u, 0x00576f00u, 1u, 0xffu, {1u, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0a4u, 127u, 0x00576f00u, 1u, 0xffu, {2u, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0a4u, 128u, 0x00576f00u, 1u, 0xffu, {3u, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0ccu, 129u, 0x005815b0u, 2u, 0xffu, {0u, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0ccu, 130u, 0x005815b0u, 2u, 0xffu, {1u, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0ccu, 131u, 0x005815b0u, 2u, 0xffu, {0u, 1u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0ccu, 132u, 0x005815b0u, 2u, 0xffu, {1u, 1u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0fcu, 133u, 0x00579860u, 3u, 0xffu, {0xa5u, 0x9ff8ecu, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0fcu, 134u, 0x00579860u, 3u, 0xffu, {0xa6u, 0x9ff8bcu, 1u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0fcu, 135u, 0x00579860u, 3u, 0xffu, {0xa7u, 0x9ff924u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0fcu, 210u, 0x00579860u, 3u, 0xffu, {0xa8u, 0x9ff910u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0fcu, 211u, 0x00579860u, 3u, 0xffu, {0xa9u, 0x9ff858u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0fcu, 212u, 0x00579860u, 3u, 0xffu, {0xaau, 0x9ff840u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0fcu, 213u, 0x00579860u, 3u, 0xffu, {0xabu, 0x9ff89cu, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0fcu, 214u, 0x00579860u, 3u, 0xffu, {0xacu, 0x9ff870u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x1fcu, 215u, 0x00581e40u, 5u, 0xffu, {0x4du, 0u, 0u, 0x9ffa5cu, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x1fcu, 216u, 0x00581e40u, 5u, 0xffu, {0x4eu, 0u, 0u, 0x9ffa2cu, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x1fcu, 217u, 0x00581e40u, 5u, 0xffu, {0x4fu, 0u, 0u, 0x9ffa9cu, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x1fcu, 218u, 0x00581e40u, 5u, 0xffu, {0x50u, 0u, 0u, 0x9ffa80u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0fcu, 219u, 0x00579860u, 3u, 0xffu, {0xadu, 0x9ff990u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0fcu, 220u, 0x00579860u, 3u, 0xffu, {0xaeu, 0x9ff950u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0fcu, 221u, 0x00579860u, 3u, 0xffu, {0xafu, 0x9ff9f4u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0fcu, 222u, 0x00579860u, 3u, 0xffu, {0xb0u, 0x9ff9c4u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0fcu, 223u, 0x00579860u, 3u, 0xffu, {0xb1u, 0x9ffb80u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0fcu, 224u, 0x00579860u, 3u, 0xffu, {0xb2u, 0x9ffb48u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0fcu, 225u, 0x00579860u, 3u, 0xffu, {0xb3u, 0x9ffbd0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0c8u, 136u, 0x0057f8b0u, 2u, 0xffu, {0xb4u, 0x9ffbbcu, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0c8u, 137u, 0x0057f8b0u, 2u, 0xffu, {0xb5u, 0x9ffaecu, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0c8u, 138u, 0x0057f8b0u, 2u, 0xffu, {0xb6u, 0x9ffac8u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0c8u, 139u, 0x0057f8b0u, 2u, 0xffu, {0xb7u, 0x9ffb24u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0b0u, 187u, 0x00580ef0u, 0u, 0xffu, {0u, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0ccu, 188u, 0x00577320u, 0u, 0xffu, {0u, 0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0c4u, 191u, 0x0057cee0u, 3u, 0x02u, {0x94u, 0x9ffb0cu, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0c4u, 192u, 0x0057cee0u, 3u, 0x02u, {0x95u, 0x9ffca0u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0c4u, 189u, 0x0057cee0u, 3u, 0x02u, {0x92u, 0x9ffc90u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0c4u, 190u, 0x0057cee0u, 3u, 0x02u, {0x93u, 0x9ffcc8u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0c4u, 193u, 0x0057cee0u, 3u, 0x02u, {0x96u, 0x9ffcb4u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0c4u, 194u, 0x0057cee0u, 3u, 0x02u, {0x97u, 0x9ffc38u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0c4u, 196u, 0x0057cee0u, 3u, 0x02u, {0x99u, 0x9ffc14u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0c4u, 195u, 0x0057cee0u, 3u, 0x02u, {0x98u, 0x9ffc60u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0c4u, 197u, 0x0057cee0u, 3u, 0x02u, {0x9au, 0x9ffc4cu, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0c4u, 198u, 0x0057cee0u, 3u, 0x02u, {0x9bu, 0x9ffd6cu, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0c4u, 199u, 0x0057cee0u, 3u, 0x02u, {0x9cu, 0x9ffd58u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0c4u, 200u, 0x0057cee0u, 3u, 0x02u, {0x9du, 0x9ffda4u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0c4u, 201u, 0x0057cee0u, 3u, 0x02u, {0x9eu, 0x9ffd8cu, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0c4u, 202u, 0x0057cee0u, 3u, 0x02u, {0x9fu, 0x9ffd08u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0c4u, 203u, 0x0057cee0u, 3u, 0x02u, {0xa0u, 0x9ffce8u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0c4u, 204u, 0x0057cee0u, 3u, 0x02u, {0xa1u, 0x9ffd40u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0c4u, 205u, 0x0057cee0u, 3u, 0x02u, {0xa2u, 0x9ffd1cu, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0c4u, 206u, 0x0057cee0u, 3u, 0x02u, {0xa3u, 0x9ffdd8u, 0u, 0u, 0u}, 0x00000000u},
    {ShaderFinalizeEntryKind::kDirectCtor, 0x0c4u, 207u, 0x0057cee0u, 3u, 0x02u, {0xa4u, 0x9ffdc8u, 0u, 0u, 0u}, 0x00000000u},
};

// Exact 54-entry tail override sequence from Decomp/native/shader_finalize.S
// (VA 0x53549f..0x53561e).
const ShaderFinalizeOverride kShaderFinalizeOverrides[kShaderFinalizeOverrideCount] = {
    {5u,  34u, 32u}, {5u,  35u, 32u}, {5u,  45u, 32u},
    {5u,  46u, 32u}, {5u,  71u, 32u}, {5u,  72u, 32u},
    {5u, 112u, 32u}, {5u, 110u, 32u}, {5u, 107u, 32u},
    {5u, 104u, 32u}, {4u,  22u, 22u}, {4u,  25u, 21u},
    {4u,  34u, 21u}, {4u,  35u, 21u}, {4u,  45u, 21u},
    {4u,  46u, 21u}, {4u,  71u, 21u}, {4u,  72u, 21u},
    {4u, 112u, 21u}, {4u, 110u, 21u}, {4u, 107u, 21u},
    {4u, 104u, 21u}, {2u,  23u, 23u}, {2u, 191u, 30u},
    {2u, 192u, 30u}, {2u, 193u, 29u}, {2u, 196u, 29u},
    {2u, 195u, 29u}, {2u, 194u, 29u}, {2u, 201u, 29u},
    {2u,  55u, 26u}, {2u,  56u, 26u}, {2u,  57u, 26u},
    {2u,  60u, 26u}, {2u,  63u, 28u}, {2u, 204u, 27u},
    {2u, 205u, 27u}, {2u,  58u, 27u}, {2u,  59u, 27u},
    {2u,  61u, 27u}, {2u,  62u, 27u}, {2u,  64u, 27u},
    {2u,  65u, 27u}, {2u,  25u, 25u}, {2u,  34u, 25u},
    {2u,  35u, 25u}, {2u,  45u, 25u}, {2u,  46u, 25u},
    {2u,  71u, 25u}, {2u,  72u, 25u}, {2u, 112u, 25u},
    {2u, 110u, 25u}, {2u, 107u, 25u}, {2u, 104u, 25u},
};

} // namespace

void bind_shader_common_parameters(
    ConstantTable*& vertex_constants,
    ConstantTable*& pixel_constants,
    ParameterHandle (&common_handles)[kShaderCommonParameterCount],
    const ShaderCommonParameterHooks& hooks) {
    for (const CommonParamSpec& spec : kShaderCommonParamSpecs) {
        // Reload table pointer afresh before every lookup in case callbacks mutate it.
        ConstantTable* const table = spec.is_pixel ? pixel_constants : vertex_constants;
        ParameterHandle const handle =
            (hooks.lookup_parameter != nullptr)
                ? hooks.lookup_parameter(table, spec.name, hooks.user_data)
                : lookup_shader_parameter(table, spec.name);
        common_handles[spec.handle_index] = handle;
    }
}

RearViewShader& init_rear_view_shader(RearViewShader& shader,
                                      std::uint32_t program_index,
                                      const ShaderCtorHooks& hooks) {
    init_base_with_hooks(shader.base, shader.common_handles, hooks);
    shader.base.vtable = kWsShaderRearViewVtable;

    const ShaderProgramEntry entry = resolve_indexed_program(program_index, hooks);
    shader.vertex_shader = entry.vertex_shader;
    shader.pixel_shader = entry.pixel_shader;
    shader.base.unknown_04 = entry.vertex_shader;
    shader.base.unknown_08 = entry.pixel_shader;
    shader.vertex_constants = entry.vertex_constants;
    shader.world_view_projection =
        lookup_slot9_by_name(shader.vertex_constants, "gMtxWorldViewProj");
    return shader;
}

CarLiveryShader& init_car_livery_shader(CarLiveryShader& shader,
                                        std::uint32_t program_index,
                                        std::uint32_t field_0c,
                                        std::uint32_t variant_58,
                                        const ShaderCtorHooks& hooks) {
    init_base_with_hooks(shader.base, shader.common_handles, hooks);
    shader.base.vtable = kWsShaderCarLiveryVtable;
    shader.field_5c = 0u;
    for (std::uint32_t& v : shader.tail_1c8) {
        v = 0u;
    }
    shader.tail_1d8 = 1.0f;
    shader.tail_1dc = 0u;
    shader.tail_1e0 = 0u;
    shader.flag_1e4 = 0u;
    shader.field_1e8 = 0u;
    shader.field_0c = field_0c;
    shader.base.fields_0c_through_38[0] = field_0c;
    shader.variant_58 = variant_58;

    fill_identity_4x4(shader.transform);

    const ShaderProgramEntry entry = resolve_indexed_program(program_index, hooks);
    shader.vertex_shader = entry.vertex_shader;
    shader.pixel_shader = entry.pixel_shader;
    shader.base.unknown_04 = entry.vertex_shader;
    shader.base.unknown_08 = entry.pixel_shader;
    shader.vertex_constants = entry.vertex_constants;
    shader.pixel_constants = entry.pixel_constants;

    static const ParamLookupSpec<CarLiveryShader> kLookups[] = {
        {false, "matWorldViewProj",      &CarLiveryShader::world_view_projection},
        {false, "matInvView",            &CarLiveryShader::inverse_view},
        {false, "vCameraPos",            &CarLiveryShader::camera_position},
        {false, "matWorld",              &CarLiveryShader::world_matrix},
        {false, "matWorldInverse",       &CarLiveryShader::world_inverse},
        {false, "carWorld",              &CarLiveryShader::car_world},
        {false, "cameraPos",             &CarLiveryShader::camera_pos},
        {false, "lightDir",              &CarLiveryShader::light_dir},
        {false, "modelSpaceLightDir",    &CarLiveryShader::model_space_light_dir},
        {false, "modelSpaceLightDir2",   &CarLiveryShader::model_space_light_dir2},
        {false, "modelSpaceLightDir3",   &CarLiveryShader::model_space_light_dir3},
        {true,  "lightAmbient",          &CarLiveryShader::light_ambient},
        {true,  "lightDiffuse",          &CarLiveryShader::light_diffuse},
        {true,  "lightSpecular",         &CarLiveryShader::light_specular},
        {true,  "mudScratchChromeBlend", &CarLiveryShader::mud_scratch_chrome_blend},
        {true,  "g_reflectionStrength",  &CarLiveryShader::reflection_strength},
        {true,  "g_reflectionAmbient",   &CarLiveryShader::reflection_ambient},
        {true,  "g_reflectionFalloff",   &CarLiveryShader::reflection_falloff},
        {true,  "g_dirtScale",           &CarLiveryShader::dirt_scale},
        {true,  "g_damageScale",         &CarLiveryShader::damage_scale},
        {false, "g_mudArray",            &CarLiveryShader::mud_array},
        {false, "g_scratchArray",        &CarLiveryShader::scratch_array},
        {false, "g_mudScratch",          &CarLiveryShader::mud_scratch},
        {true,  "g_tightness",           &CarLiveryShader::tightness},
        {true,  "g_tightness2",          &CarLiveryShader::tightness2},
        {true,  "g_color0",              &CarLiveryShader::color0},
        {true,  "g_color1",              &CarLiveryShader::color1},
        {true,  "g_color2",              &CarLiveryShader::color2},
        {true,  "g_noiseScale",          &CarLiveryShader::noise_scale},
        {true,  "g_dirtSlider",          &CarLiveryShader::dirt_slider},
        {true,  "g_dirtColor",           &CarLiveryShader::dirt_color},
        {true,  "g_reflectionGreyScale", &CarLiveryShader::reflection_grey_scale},
        {true,  "g_reflectionHDR",       &CarLiveryShader::reflection_hdr},
        {true,  "g_envMapScroll",        &CarLiveryShader::env_map_scroll},
    };
    run_table_lookups(shader, kLookups, hooks);

    if (hooks.init_common != nullptr) {
        notify_common_hook(shader,
                           shader.vertex_constants,
                           shader.pixel_constants,
                           shader.common_handles,
                           hooks);
    } else {
        ShaderCommonParameterHooks common_hooks{};
        common_hooks.lookup_parameter = hooks.lookup_parameter;
        common_hooks.user_data = hooks.user_data;
        bind_shader_common_parameters(shader.vertex_constants,
                                      shader.pixel_constants,
                                      shader.common_handles,
                                      common_hooks);
    }
    return shader;
}

const ShaderFinalizeDescriptor* get_shader_finalize_descriptor(std::size_t call_index) {
    if (call_index >= kShaderFinalizeCount) {
        return nullptr;
    }
    return &kShaderFinalizeDescriptors[call_index];
}

const ShaderFinalizeOverride* get_shader_finalize_override(std::size_t override_index) {
    if (override_index >= kShaderFinalizeOverrideCount) {
        return nullptr;
    }
    return &kShaderFinalizeOverrides[override_index];
}

void finalize_shaders(ShaderManager& manager, const ShaderFinalizeHooks& hooks) {
    ShaderBinding** const base_table = manager.bindings.tables[0];
    if (hooks.active_table_slot != nullptr) {
        *hooks.active_table_slot = base_table;
    }

    ShaderBinding* prev_ecx_shader = nullptr;
    for (std::size_t i = 0; i != kShaderFinalizeCount; ++i) {
        const ShaderFinalizeDescriptor& desc = kShaderFinalizeDescriptors[i];
        void* const storage =
            (hooks.allocate_shader != nullptr)
                ? hooks.allocate_shader(desc.alloc_size, hooks.user_data)
                : nullptr;

        ShaderBinding* constructed = nullptr;
        if (storage != nullptr) {
            if (desc.kind == ShaderFinalizeEntryKind::kInlineRearView &&
                hooks.construct_inline_rear_view != nullptr) {
                constructed =
                    hooks.construct_inline_rear_view(desc, storage, manager, hooks.user_data);
            } else if (desc.kind == ShaderFinalizeEntryKind::kInlineCarLivery &&
                       hooks.construct_inline_car_livery != nullptr) {
                constructed =
                    hooks.construct_inline_car_livery(desc, storage, manager, hooks.user_data);
            } else if (hooks.construct_shader != nullptr) {
                constructed = hooks.construct_shader(
                    desc, storage, prev_ecx_shader, manager, hooks.user_data);
            }
        }

        if (desc.kind == ShaderFinalizeEntryKind::kDirectCtor) {
            prev_ecx_shader = constructed;
        }

        // Reload active table pointer (+0xE18) before each store, matching original assembly.
        ShaderBinding** const target_table =
            (hooks.active_table_slot != nullptr) ? *hooks.active_table_slot : base_table;
        if (target_table != nullptr && desc.slot_index < ShaderBindings::kColumnCount) {
            target_table[desc.slot_index] = constructed;
        }
    }

    // Copy 11 initial entries (0..10) from tables[0] into tables[1..5] (0x460-byte stride).
    for (std::size_t table = 1u; table != ShaderBindings::kTableCount; ++table) {
        for (std::size_t col = 0u; col != kShaderFinalizePrefixCopyCount; ++col) {
            manager.bindings.tables[table][col] = manager.bindings.tables[0][col];
        }
    }

    // Fill three 269-entry (0x10d) ranges [11..279] with shared pointers from tables[0]:
    //   tables[2][11..279] <- tables[0][24] (+0xE7C)
    //   tables[4][11..279] <- tables[0][20] (+0xE6C)
    //   tables[5][11..279] <- tables[0][31] (+0xE98)
    for (std::size_t i = 0u; i != kShaderFinalizeRangeFillCount; ++i) {
        manager.bindings.tables[2][kShaderFinalizeRangeFillStart + i] =
            manager.bindings.tables[0][24];
    }
    for (std::size_t i = 0u; i != kShaderFinalizeRangeFillCount; ++i) {
        manager.bindings.tables[4][kShaderFinalizeRangeFillStart + i] =
            manager.bindings.tables[0][20];
    }
    for (std::size_t i = 0u; i != kShaderFinalizeRangeFillCount; ++i) {
        manager.bindings.tables[5][kShaderFinalizeRangeFillStart + i] =
            manager.bindings.tables[0][31];
    }

    // Apply all 54 individual pointer overrides from tables[0] into tables[5], [4], and [2].
    for (const ShaderFinalizeOverride& ov : kShaderFinalizeOverrides) {
        manager.bindings.tables[ov.dst_table][ov.dst_column] =
            manager.bindings.tables[0][ov.src_column];
    }
}

} // namespace rr::recovered::render
