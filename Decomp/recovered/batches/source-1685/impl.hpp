#ifndef RIFF_FAST_VECTOR_LENGTH_GUARD_HPP
#define RIFF_FAST_VECTOR_LENGTH_GUARD_HPP

#include <stddef.h>
#include <stdint.h>

#ifdef _MSC_VER
#define RIFF_THISCALL __thiscall
#else
#define RIFF_THISCALL __attribute__((thiscall))
#endif

namespace riff {

// Three-address header of the original "vectorfast<T>" container, observed at
// [ecx], [ecx+4] and [ecx+8].  The recovered instantiation holds 4-byte
// elements.  Addresses stay 32-bit because the original performs all pointer
// arithmetic modulo 2^32.
struct FastU32Vector {
    uint32_t begin;         // _Myfirst
    uint32_t end;           // _Mylast
    uint32_t capacity_end;  // _Myend

    // Integration dependency, original VA 0x426800 (accepted reference
    // "u32-vector-reallocate").  It allocates capacity elements, moves the
    // live range from the old block, deletes the old block and retargets the
    // three header fields.  The port must supply an equivalent routine.
    void RIFF_THISCALL reallocate(uint32_t capacity);

    // Recovered original VA 0x561740 (RVA 0x161740, 101 bytes):
    // vectorfast<unsigned>::_Reserve's count==1 specialization used by the
    // push_back fast paths.  The original body reads no stack argument at
    // all; callers pass an arbitrary dword that RET 4 discards.  The single
    // argument is kept only to model the observed ABI.
    void RIFF_THISCALL ensure_one_spare(uint32_t unused_argument);
};

} // namespace riff

// Port-supplied replacement for the MSVCP120 std::_Xlength_error(char const*)
// call at 0x56176c.  The original does not return from this call; a Linux
// port must raise/abort equivalently.  The message is the original .rdata
// text found at VA 0x9fdf88.
extern "C" void riff_fast_vector_length_error(const char* message);
extern const char riff_fast_vector_length_message[];

#endif
