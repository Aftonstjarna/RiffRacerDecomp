#ifndef RIFF_HTTP_REQUEST_HEADER_APPEND_HPP
#define RIFF_HTTP_REQUEST_HEADER_APPEND_HPP

#include <stdint.h>

#if defined(_MSC_VER)
#define RIFF_THISCALL __thiscall
#elif defined(__i386__)
#define RIFF_THISCALL __attribute__((thiscall))
#else
#define RIFF_THISCALL
#endif

// Original 32-bit narrow-string object used by Game.exe 0x4420b0 / 0x47ac40 /
// 0x416af0.  The first 16 bytes are either inline characters or a heap pointer
// in their first word; length is at +0x10 and capacity at +0x14.  Capacity 16
// and above selects heap storage.
struct NarrowString {
    union Storage {
        char local[16];
        char* heap;
    } storage;
    uint32_t length;
    uint32_t capacity;

    // External accepted helpers; not recovered by this bounded task.
    // 0x4420b0: this=destination, (source string, source position, count).
    NarrowString* RIFF_THISCALL append_substring(const NarrowString* source,
                                                 uint32_t position,
                                                 uint32_t count);
    // 0x47ac40: this=destination, (destination position, source string,
    // source position, count).
    NarrowString* RIFF_THISCALL insert_string_range(uint32_t position,
                                                    const NarrowString* source,
                                                    uint32_t source_position,
                                                    uint32_t count);
    // 0x416af0: move-construct from a mutable string, consuming its buffer.
    NarrowString* RIFF_THISCALL move_construct(NarrowString* source);
};

static_assert(sizeof(NarrowString) == 24, "original i386 narrow-string layout");

// Recovered Game.exe 0x576e80.  The original is called with the output slot in
// ECX, the left operand in EDX and the right operand as a caller-cleaned stack
// argument.  That is not a source-level MSVC/GCC convention, so this portable
// form makes the output slot explicit; the behavioral harness reproduces the
// original register form for the oracle call.
NarrowString* http_request_header_append(NarrowString* output,
                                         NarrowString* left,
                                         NarrowString* right);

#endif
