#ifndef UI_OWNED_RECORD_HPP
#define UI_OWNED_RECORD_HPP
#include <stdint.h>
#include <stddef.h>

// Original 32-bit layout: four words, one byte, then three padding bytes.
// The pointed object's first word points to a table whose second word is the
// signed byte displacement to the reference-counted base subobject.
struct UiOwnedRecord {
    void *object;
    uint32_t word4;
    uint32_t word8;
    uint32_t word12;
    uint8_t flag16;
    uint8_t padding[3];
};

struct UiOwnedRecords {
    UiOwnedRecord *begin;
    UiOwnedRecord *end;
    UiOwnedRecord *capacity_end;

    // External original helper at 0x44bd30. It may move the backing storage.
    void ensure_spare(UiOwnedRecord *old_end);
    void append(const UiOwnedRecord *source);
};
#endif
