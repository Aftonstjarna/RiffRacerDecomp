#ifndef RIFF_WIDE_ASSIGN_HPP
#define RIFF_WIDE_ASSIGN_HPP
#include <stdint.h>
#if defined(_MSC_VER)
#define RIFF_THISCALL __thiscall
#else
#define RIFF_THISCALL __attribute__((thiscall))
#endif

// Game.exe x86 string layout: eight UTF-16 code units of inline storage,
// or a 32-bit pointer, followed by length and capacity (excluding terminator).
struct WideString {
    union Storage {
        uint16_t inline_text[8];
        uint16_t* heap_text;
    } storage;
    uint32_t length;
    uint32_t capacity;

    WideString* RIFF_THISCALL move_assign(WideString* source);
};

// CRT operator delete at IAT 0x92d4b0. The port must bind this to the
// allocator paired with the original string's heap allocations.
void wide_string_delete(void* allocation);
#endif
