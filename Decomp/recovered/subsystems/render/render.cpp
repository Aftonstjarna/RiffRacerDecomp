#include "render.hpp"

namespace rr::recovered::render {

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

void cleanup_shader_bindings(ShaderBindings& bindings) {
    for (std::size_t column = 0; column != ShaderBindings::kColumnCount; ++column) {
        for (std::size_t table = 0; table != ShaderBindings::kTableCount; ++table) {
            auto* binding = bindings.tables[table][column];
            if (binding != nullptr && binding->release != nullptr) {
                binding->release(binding);
            }
        }
    }
    // The original does not clear the tables or deduplicate shared pointers.
}

} // namespace rr::recovered::render
