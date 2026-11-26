#ifndef RIFF_WIDE_ENTRY_VECTOR_REALLOCATE_HPP
#define RIFF_WIDE_ENTRY_VECTOR_REALLOCATE_HPP

#include <stdint.h>

#ifdef _MSC_VER
#define RIFF_THISCALL __thiscall
#define RIFF_NORETURN __declspec(noreturn)
#elif defined(__i386__)
#define RIFF_THISCALL __attribute__((thiscall))
#define RIFF_NORETURN __attribute__((noreturn))
#else
#define RIFF_THISCALL
#define RIFF_NORETURN
#endif

// Vector header observed in Game.exe at [ecx], [ecx+4] and [ecx+8].
// Element records are 28 bytes and all three fields are 32-bit addresses,
// so the original pointer arithmetic wraps modulo 2^32.
struct WideEntryVector {
    uint32_t begin;         // first allocated element
    uint32_t end;           // one past the last constructed element
    uint32_t capacity_end;  // one past the last allocated element slot

    // Recovered Game.exe VA 0x561c80..0x561d33 (RVA 0x161c80, 179 bytes).
    // The single stack argument is the requested element capacity.  RET 4
    // discards it, so this is an ordinary i386 __thiscall member.
    void RIFF_THISCALL reallocate(uint32_t capacity);
};

// ---------------------------------------------------------------------------
// Port integration dependencies.  The original routine reaches these through
// absolute addresses, so the recovered source keeps them as separately
// supplied operations rather than inlining another recovered scope.
//
//   wide_entry_allocate        IAT 0x92d4b4, MSVC operator new (cdecl)
//   wide_entry_deallocate      IAT 0x92d4b0, MSVC operator delete (cdecl)
//   wide_entry_bad_alloc       IAT 0x92d164, std::_Xbad_alloc (no arguments)
//   wide_entry_move_elements   original VA 0x562260 (168 bytes)
//   wide_entry_destroy_elements original VA 0x5620e0 (373 bytes)
//
// The move helper is a register-argument helper: ECX is the first element,
// EDX is one past the last element and the destination address is the stack
// argument.  The destroy helper takes ECX/EDX only.  Both ignore the extra
// stack words the original reallocator pushes, so those words are not part of
// this interface.  wide_entry_move_elements returns the destination end in
// the original; the reallocator discards that return value.
// ---------------------------------------------------------------------------
extern "C" void* wide_entry_allocate(uint32_t byte_count);
extern "C" void wide_entry_deallocate(uint32_t address);
extern "C" RIFF_NORETURN void wide_entry_bad_alloc();
extern "C" uint32_t wide_entry_move_elements(uint32_t first, uint32_t last,
                                             uint32_t destination);
extern "C" void wide_entry_destroy_elements(uint32_t first, uint32_t last);

#endif
