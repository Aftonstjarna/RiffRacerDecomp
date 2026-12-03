#include "impl.hpp"

// Game.exe VA 0x44bd30..0x44bdc2 (RVA 0x4bd30, 146 bytes).
//
// This routine is the count==1 specialization of Dinkumware
// std::vector<Record20>::_Reserve with _Grow_to inlined, used by the 20-byte
// UI/sprite record vector append routine at VA 0x44b9a0 (call sites 0x44b9d2
// and 0x44ba25). Both callers push the old `end` pointer onto the stack, but
// 0x44bd30 never loads [esp+...]; RET 4 simply discards that dead argument.
//
// Every element count is computed via signed 32-bit truncating division by 20
// (implemented in the original by IMUL 0x66666667, SAR edx,3, and sign-bit
// adjustment) and then compared as an unsigned 32-bit value:
//   - Spare slots = (int32_t)(capacity_end - end) / 20. If (uint32_t)spare >= 1,
//     the function returns immediately (this includes negative differences <= -20,
//     while differences in [-19, +19] yield 0 and proceed to growth).
//   - Size = (int32_t)(end - begin) / 20. The length guard checks
//     max_size() - size < 1 with max_size() == 0x0ccccccc (0x0ccccccc * 20 ==
//     0xfffffff0). Because signed 32-bit division by 20 only produces values in
//     [-107374182, +107374182] ([-0x06666666, +0x06666666]), max_size() - size
//     modulo 2^32 lies in [0x06666666, 0x13333332] and is never 0; the
//     std::_Xlength_error call at 0x44bd79 is therefore unreachable for any
//     32-bit header, though retained here for fidelity.
//   - Growth computes required = size + 1 and capacity = (int32_t)(capacity_end
//     - begin) / 20, then half = (uint32_t)capacity >> 1. If
//     max_size() - half < capacity (unsigned), the geometric term saturates to
//     0; otherwise it is capacity + half. The final count passed to
//     reserve_records (VA 0x44bc30) is max(grown, required) under unsigned
//     comparison.

extern const char ui_record20_length_message[] = "vector<T> too long";

namespace {

const uint32_t kRecordSize = 20u;
const uint32_t kMaxRecords = 0x0cccccccu; // max_size() for 20-byte records

inline int32_t signed_record_count(uint32_t byte_difference) {
    return static_cast<int32_t>(byte_difference) /
           static_cast<int32_t>(kRecordSize);
}

} // namespace

void RIFF_THISCALL UiRecord20Vector::ensure_spare(uint32_t unused_argument) {
    (void)unused_argument; // dead in the original; RET 4 only discards it

    const uint32_t spare =
        static_cast<uint32_t>(signed_record_count(capacity_end - end));
    if (spare >= 1u) {
        return;
    }

    const uint32_t size =
        static_cast<uint32_t>(signed_record_count(end - begin));

    if (kMaxRecords - size < 1u) {
        ui_record20_length_error(ui_record20_length_message);
    }

    const uint32_t required = size + 1u;
    const uint32_t capacity =
        static_cast<uint32_t>(signed_record_count(capacity_end - begin));

    const uint32_t half = capacity >> 1u;
    uint32_t grown =
        (kMaxRecords - half < capacity) ? 0u : (capacity + half);
    if (grown < required) {
        grown = required;
    }

    reserve_records(grown);
}
