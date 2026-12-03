#pragma once
// Integrated Tier-3 behavioral recovery for Riff Racer render/shader helpers.
// Portable C++17 representation derived from Decomp/recovered/render_helpers.{hpp,cpp}.
#include "../common/types.hpp"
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

// Shader binding cleanup (original VA [0x52f5b0, 0x52f5f3)): column-major traversal without clearing.
void cleanup_shader_bindings(ShaderBindings& bindings);

} // namespace rr::recovered::render
