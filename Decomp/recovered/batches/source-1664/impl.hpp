#ifndef WIDE_ENTRY_VECTOR_APPEND_HPP
#define WIDE_ENTRY_VECTOR_APPEND_HPP

#include <stddef.h>
#include <stdint.h>

#ifdef _MSC_VER
#define RIFF_THISCALL __thiscall
#else
#define RIFF_THISCALL __attribute__((thiscall))
#endif

// Original i386 wide string used by the 28-byte wide-entry vector.  Eight
// UTF-16 code units are stored inline; capacity >= 8 selects the pointed-to
// allocation.  The first four bytes are the heap address in that case.
union WideStringStorage {
    uint16_t local[8];
    uint32_t heap;
};

struct WideString {
    WideStringStorage storage;
    uint32_t length;
    uint32_t capacity;

    // Original helper at 0x44f6f0 (accepted reference "wide-move-construct").
    // It is an integration dependency of append and is intentionally not
    // reimplemented here.  The original consumes the source object.
    void RIFF_THISCALL move_construct_from(WideString& source);
};

// One vector element: a leading 32-bit value followed by the 24-byte wide
// string.  The original append copies the leading word and move-constructs
// the string; no other bytes belong to the record.
struct WideEntry {
    uint32_t leading; // first 32-bit word; exact original meaning unresolved
    WideString name;
};

// Original vector header: begin, end and one-past-capacity addresses.  These
// are 32-bit addresses in the original and are kept as such so that wrapping
// pointer arithmetic follows the original instructions.
struct WideEntryVector {
    uint32_t begin;
    uint32_t end;
    uint32_t capacity_end;

    // Original helper at 0x561b80 (accepted reference
    // "wide-entry-vector-ensure-spare").  It ignores its stack argument in
    // the original but append still passes the pre-growth end value.
    void RIFF_THISCALL ensure_spare(uint32_t end_value);

    // Original function at 0x5614e0 (RVA 0x1614e0), 150 bytes.
    void RIFF_THISCALL append(WideEntry& value);
};

#endif
