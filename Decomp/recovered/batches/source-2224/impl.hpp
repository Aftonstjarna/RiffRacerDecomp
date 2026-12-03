#ifndef RECORD40_RANGE_COPY_52C9B0_HPP
#define RECORD40_RANGE_COPY_52C9B0_HPP
#include <stdint.h>

// Opaque 40-byte record. Field meanings are not established by VA 0x52c9b0.
struct Record40 {
    uint32_t words[10];
};
static_assert(sizeof(Record40) == 40, "original record size");

// Original ABI at VA 0x52c9b0 (60 bytes):
//   ECX = first record, EDX = end record, [ESP+4] = destination pointer.
//   Returns the advanced destination in EAX. The original ends in a plain RET,
//   so the caller removes the stack argument; GCC's i386 fastcall adapter used
//   by the test harness differs only in that cleanup detail.
// Copying is live and forward over 40-byte records. Inside each record the
// original loads and stores 16 bytes, then 16 bytes, then 8 bytes, so an
// overlapping destination can observe already-overwritten source bytes.
Record40* record40_range_copy_52c9b0(const Record40* first, const Record40* last,
                                     Record40* destination);
#endif
