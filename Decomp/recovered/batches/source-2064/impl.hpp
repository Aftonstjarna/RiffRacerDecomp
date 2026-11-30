#ifndef RIFF_RESOURCE_RECORD_APPEND_HPP
#define RIFF_RESOURCE_RECORD_APPEND_HPP
#include <stdint.h>

// 32-bit original layout: [begin, end, capacity_end]. Element and owner
// names are provisional. A reference is a pointer to an object whose first
// word points to a table containing the reference-subobject offset at +4.
struct ResourceRecord;
struct ResourceRecordVector {
    ResourceRecord** begin;
    ResourceRecord** end;
    ResourceRecord** capacity_end;
    void append(ResourceRecord* const* source);
};

// Port integration point for original thiscall helper 0x4428f0. The helper
// ignores its stack argument and may replace all three vector pointers.
void resource_record_ensure_spare(ResourceRecordVector& vector);
#endif
