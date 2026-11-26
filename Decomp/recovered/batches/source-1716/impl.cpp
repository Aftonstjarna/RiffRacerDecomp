#include "impl.hpp"

namespace riff_recovered {

// Original VA 0x00448a10 .. 0x00448afb (236 bytes), RET 4.
//
// Instruction-level behavior preserved here:
//  * the first value is read and stored before the second value is read;
//  * record_begin is loaded after the second value read but record_end is
//    re-read for every comparison;
//  * every non-null 0x14-byte attachment receives factor*(base*scale), and
//    bit 3 of its +0x170 flags is ORed when either stored float differs
//    (unordered compares count as a difference);
//  * both attachment floats are written even when the dirty bit is set;
//  * vtable slot 0x74 is called on this object, then on every element of the
//    child pointer vector.  child_begin is loaded once after the self call,
//    while child_end is re-read after every element, so callback mutation of
//    the range is followed exactly as in the original.
void RIFF_ITEM_THISCALL ScaleItem::set_scale(const float* values) {
    // The original reads values[0], stores +0xac, then reads values[1],
    // loads record_begin, stores +0xb0, and only then starts the record loop.
    const float first = values[0];
    scale_x = first;
    const float second = values[1];
    ScaleRecord* record = record_begin;
    scale_y = second;

    while (record != record_end) {
        ScaleAttachment* const attachment = record->attachment;
        if (attachment != 0) {
            // Keep the original multiply order and dependence:
            // (base_x * scale_x), (base_y * scale_y),
            // factor_x * first_product, factor_y * second_product.  The named
            // locals also keep the left operand as the SSE destination in the
            // fixed GCC -O0 build, matching the original's NaN payload
            // propagation for signaling/quiet NaNs.
            const float base_left_x = base_x;
            const float scale_right_x = scale_x;
            const float scaled_x = base_left_x * scale_right_x;
            const float base_left_y = base_y;
            const float scale_right_y = scale_y;
            const float scaled_y = base_left_y * scale_right_y;
            const float factor_left_x = factor_x;
            const float scaled_right_x = scaled_x;
            const float new_x = factor_left_x * scaled_right_x;
            const float factor_left_y = factor_y;
            const float scaled_right_y = scaled_y;
            const float new_y = factor_left_y * scaled_right_y;

            // IEEE unordered compares behave like C++ !=: NaN counts as a
            // change.  The original short-circuits the second compare when
            // the first one already differs.
            if (attachment->scale_x != new_x ||
                attachment->scale_y != new_y) {
                attachment->dirty_flags |= 0x8u;
            }
            attachment->scale_x = new_x;
            attachment->scale_y = new_y;
        }
        ++record; // exactly 0x14 bytes by ScaleRecord's asserted size
    }

    vtable->slot_74(this);

    ScaleItem** child = child_begin;
    while (child != child_end) {
        ScaleItem* const object = *child;
        object->vtable->slot_74(object);
        ++child;
    }
}

} // namespace riff_recovered
