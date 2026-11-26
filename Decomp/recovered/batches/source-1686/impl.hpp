#ifndef RIFF_WIDE_ENTRY_VECTOR_ENSURE_SPARE_HPP
#define RIFF_WIDE_ENTRY_VECTOR_ENSURE_SPARE_HPP

#include <stdint.h>

#ifdef _MSC_VER
#define RIFF_THISCALL __thiscall
#elif defined(__i386__)
#define RIFF_THISCALL __attribute__((thiscall))
#else
#define RIFF_THISCALL
#endif

// The 28-byte-element vector header observed at [ecx], [ecx+4] and [ecx+8]
// in Game.exe.  All three fields are 32-bit addresses, so the original
// pointer arithmetic wraps modulo 2^32 and the recovered source keeps that
// representation instead of using host pointers.
struct WideEntryVector {
    uint32_t begin;         // first element
    uint32_t end;           // one past the last constructed element
    uint32_t capacity_end;  // one past the allocated element slots

    // Integration dependency, original VA 0x49c050 (accepted reference
    // "wide-entry-growth-policy").  Computes _Grow_to(requested) from the
    // vector's begin/capacity_end fields and returns the new element count.
    uint32_t RIFF_THISCALL growth_policy(uint32_t requested);

    // Integration dependency, original VA 0x561c80 (accepted reference
    // "wide-entry-vector-reallocate").  Allocates capacity 28-byte records,
    // moves the live range through 0x562260, releases the old block and
    // retargets begin/end/capacity_end.
    void RIFF_THISCALL reallocate(uint32_t capacity);

    // Recovered Game.exe VA 0x561b80..0x561bea (RVA 0x161b80, 106 bytes).
    // The single stack argument is never read by the original; live callers
    // pass either the current end pointer (0x561514, 0x561550) or the vector
    // itself (0x562019), and RET 4 only discards it.
    void RIFF_THISCALL ensure_spare(uint32_t unused_argument);
};

// Port-supplied replacement for the MSVCP120 std::_Xlength_error(char const*)
// import called through 0x92d168.  The original does not return; the message
// is the .rdata text at VA 0x999938.  For every possible 32-bit header this
// guard is unreachable (see impl.cpp), but it is retained for fidelity.
extern "C" void wide_entry_vector_length_error(const char* message);
extern const char wide_entry_vector_length_message[];

#endif
