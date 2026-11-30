#ifndef RIFF_RECORD20_ENSURE_SPARE_HPP
#define RIFF_RECORD20_ENSURE_SPARE_HPP
#include <stdint.h>

namespace riff {
// The first three words of the original container. Records have 20 bytes.
struct Record20Array {
    unsigned char* begin;
    unsigned char* end;
    unsigned char* capacity_end;
    // The stack argument at VA 0x52c7e0 is ignored.
    void ensure_spare(const void* unused);
};

// Integration points: the original invokes its throwing length-error handler
// and its thiscall reallocation helper, respectively. These are dependencies,
// not implementations of either helper.
void record20_length_error();
void record20_reallocate(Record20Array* array, uint32_t capacity);
}
#endif
