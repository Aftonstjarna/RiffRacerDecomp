#ifndef RIFF_THREE_POINTER_RECORD_DISPOSE_HPP
#define RIFF_THREE_POINTER_RECORD_DISPOSE_HPP

#include <stdint.h>
#include <stddef.h>

#if defined(_MSC_VER)
#define RIFF_THISCALL __thiscall
#define RIFF_CDECL __cdecl
#elif defined(__i386__)
#define RIFF_THISCALL __attribute__((thiscall))
#define RIFF_CDECL __attribute__((cdecl))
#else
#define RIFF_THISCALL
#define RIFF_CDECL
#endif

namespace riff {

// Original Game.exe VA 0x55ed40 (RVA 0x15ed40), 61 bytes.  The routine is a
// thiscall member with one stack argument that it never reads; RET 4 removes
// that argument.  Three owned blocks are released with the MSVC
// operator delete[] import (0x92d4a0) and the record itself is released with
// the scalar operator delete import (0x92d4b0).
typedef void (RIFF_CDECL *ArrayDeleteImport)(void*);
typedef void (RIFF_CDECL *ScalarDeleteImport)(void*);

// Port-supplied bindings for the two original CRT import slots.  The original
// loads the array-delete slot once on entry and reuses that pointer for all
// three block releases; it reads the scalar-delete slot at the final call.
extern ArrayDeleteImport three_pointer_array_delete;
extern ScalarDeleteImport three_pointer_scalar_delete;

// Only the 0x1c-byte prefix is observed: owned pointers at +0x00, +0x0c and
// +0x18, with eight-byte gaps whose meaning is unresolved.  The trailing word
// keeps the test fixture naturally aligned; the original record's complete
// size and the field types are not established by this routine.
struct ThreePointerRecord {
    uint8_t* owned_00;       // +0x00, released third with operator delete[]
    uint8_t  gap_04[8];      // +0x04..+0x0b, untouched
    uint8_t* owned_0c;       // +0x0c, released second with operator delete[]
    uint8_t  gap_10[8];      // +0x10..+0x17, untouched
    uint8_t* owned_18;       // +0x18, released first with operator delete[]
    uint8_t  tail_1c[4];     // +0x1c, untouched by the original routine

    ThreePointerRecord* RIFF_THISCALL dispose(uint32_t unused_argument);
};

static_assert(sizeof(void*) != 4 || offsetof(ThreePointerRecord, owned_00) == 0x00,
              "owned block 0 offset");
static_assert(sizeof(void*) != 4 || offsetof(ThreePointerRecord, owned_0c) == 0x0c,
              "owned block 1 offset");
static_assert(sizeof(void*) != 4 || offsetof(ThreePointerRecord, owned_18) == 0x18,
              "owned block 2 offset");

} // namespace riff

#endif
