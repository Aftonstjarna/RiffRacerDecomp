#ifndef RESOURCE_NAME_HANDLE_TEXT_HPP
#define RESOURCE_NAME_HANDLE_TEXT_HPP
#include <stdint.h>

// Partial layouts observed at VA 0x418540. The real manager has additional
// fields; entry +4 is a reference count in the adjacent constructor.
struct ResourceNameEntry {
    uint32_t arena_offset;
    uint32_t reference_count;
};
struct ResourceNameManager {
    uint32_t unknown_00;
    const int16_t* handle_to_entry;  // +0x04 in the original 32-bit layout
    uint32_t unknown_08[8];
    const ResourceNameEntry* entries; // +0x28 in the original 32-bit layout
};

// The singleton getter is an engine dependency: it may lazily construct the
// manager. Supplying it here keeps that behavior outside this bounded routine.
extern ResourceNameManager* resource_name_manager_get();
extern const unsigned char* resource_name_arena;
extern const char* resource_name_empty_text;

struct ResourceNameHandle {
    int32_t value;
    const char* text() const;
};
#endif
