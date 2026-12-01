#ifndef RIFF_WORKER_VIEW_HPP
#define RIFF_WORKER_VIEW_HPP
#include <stdint.h>
namespace riff {
// Original 32-bit layout. The two words at 0xf4 form the virtual base.
struct WorkerView {
    uint32_t vbtable;
    float aspect, near_value, far_value;
    uint32_t unknown_10_3c[12];
    uint32_t untouched_40;
    float transforms[3][12];
    float parameter_d4, sine_d8, cosine_dc, parameter_e0, parameter_e4, scale_e8;
    unsigned char flag_ec, untouched_ed_ef[3];
    float scale_f0;
    uint32_t virtual_vtable, virtual_count;
    WorkerView* construct(int initialize_virtual_base);
};
// Integration points: the 32-bit table address must be readable; the display
// query receives zero, and the math functions model the precise CRT bridges.
float view_sine(float);
float view_cosine(float);
int view_display_query(int);
}
#endif
