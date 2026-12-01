#ifndef GRAPHICS_RECORD68_COPY_RANGE_HPP
#define GRAPHICS_RECORD68_COPY_RANGE_HPP
#include <stdint.h>

// The semantic names of the raw fields are unknown. 0x49f0c0 receives
// begin in ECX, end in EDX and destination on the caller-cleaned stack
// (an internal register convention), returning the advanced destination in EAX.
// The C++ fastcall entry is a portable test adapter: compiler fastcall uses
// callee cleanup, while the original caller cleans the destination argument.
struct GraphicsRecord68 {
    uint32_t head;
    uint32_t member[12];
    uint32_t tail[4];
};
static_assert(sizeof(GraphicsRecord68) == 68, "record layout");
#if defined(_MSC_VER)
#define RECORD_FASTCALL __fastcall
#elif defined(__i386__)
#define RECORD_FASTCALL __attribute__((fastcall))
#else
#define RECORD_FASTCALL
#endif
GraphicsRecord68* RECORD_FASTCALL graphics_record68_copy_range(
    const GraphicsRecord68* begin, const GraphicsRecord68* end,
    GraphicsRecord68* destination);
#endif
