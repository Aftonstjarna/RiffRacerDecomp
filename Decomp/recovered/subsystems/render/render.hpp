#pragma once
// Integrated Tier-3 behavioral recovery for Riff Racer render/shader helpers.
// Portable C++17 representation derived from Decomp/recovered/render_helpers.{hpp,cpp}
// and Decomp/native/{shader_base_destructor,shader_boolean_callback,device_indexed_handle_select}.S.
#include "../common/types.hpp"
#include <cstddef>
#include <cstdint>

namespace rr::recovered::render {

inline constexpr std::uint32_t kWsShaderVtable = 0x009fe7e0u;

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
};

struct ShaderBindings {
    static constexpr std::size_t kTableCount = 6;
    static constexpr std::size_t kColumnCount = 280;
    ShaderBinding* tables[kTableCount][kColumnCount]{};
};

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

} // namespace rr::recovered::render
