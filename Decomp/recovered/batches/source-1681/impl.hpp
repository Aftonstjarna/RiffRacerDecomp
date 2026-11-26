#ifndef RIFF_NARROW_STRING_ASSIGN_CSTR_HPP
#define RIFF_NARROW_STRING_ASSIGN_CSTR_HPP

#include <stdint.h>

#ifdef _MSC_VER
#define RIFF_THISCALL __thiscall
#else
#define RIFF_THISCALL __attribute__((thiscall))
#endif

// Original i386 narrow-string layout used by the 0x44xxxx helpers.
// The first word of storage is either a heap pointer (capacity >= 16) or the
// first word of the 16-byte inline buffer.
struct NarrowString {
    union Storage {
        char local[16];
        char* heap;
    } storage;
    uint32_t length;
    uint32_t capacity;

    // External original dependencies, not recovered in this bounded task.
    NarrowString* RIFF_THISCALL append_range(const char* text, uint32_t count);
    NarrowString* RIFF_THISCALL move_construct(NarrowString* source);
};

// 0x4b2f50. cdecl: output is uninitialized storage, source is a mutable
// string that is consumed, text is a NUL-terminated byte string. Returns output.
NarrowString* narrow_string_assign_cstr(NarrowString* output,
                                        NarrowString* source,
                                        const char* text);

#endif
