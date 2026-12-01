#include "impl.hpp"
#include <stddef.h>
namespace riff {
WorkerView* WorkerView::construct(int initialize_virtual_base) {
    if (initialize_virtual_base) {
        vbtable = 0x009fa5a0u;
        virtual_vtable = 0x00ba20bcu;
        virtual_count = 0;
    }
    // MSVC virtual inheritance uses the displacement in the second vbtable word.
    const uint32_t* table = reinterpret_cast<const uint32_t*>(static_cast<uintptr_t>(vbtable));
    uint32_t* virtual_slot = reinterpret_cast<uint32_t*>(reinterpret_cast<unsigned char*>(this) + table[1]);
    *virtual_slot = 0x009fa59cu;
    near_value = 0.1f;
    far_value = 800.0f;
    for (unsigned i = 0; i != 12; ++i) unknown_10_3c[i] = 0;
    for (unsigned m = 0; m != 3; ++m) {
        for (unsigned i = 0; i != 12; ++i)
            transforms[m][i] = (i == 0 || i == 4 || i == 8) ? 1.0f : 0.0f;
    }
    parameter_e0 = 60.0f;
    parameter_e4 = 60.0f;
    scale_e8 = 1.0f;
    flag_ec = 0;
    scale_f0 = 1.0f;
    // The first transform is set to identity again by the original.
    for (unsigned i = 0; i != 12; ++i)
        transforms[0][i] = (i == 0 || i == 4 || i == 8) ? 1.0f : 0.0f;
    parameter_d4 = 60.0f;
    const float angle = 0.52359879f; // exact original single-precision 0x3f060a92
    sine_d8 = view_sine(angle);
    cosine_dc = view_cosine(angle);
    aspect = view_display_query(0) ? 4.0f / 3.0f : 16.0f / 9.0f;
    return this;
}
}
