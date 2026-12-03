#ifndef RIFF_RECOVERED_RESOURCE_PAIR_VECTOR_HPP
#define RIFF_RECOVERED_RESOURCE_PAIR_VECTOR_HPP

#include <stdint.h>

#if defined(_MSC_VER)
#define RIFF_RECOVERED_THISCALL __thiscall
#elif defined(__GNUC__) && defined(__i386__)
#define RIFF_RECOVERED_THISCALL __attribute__((thiscall))
#else
#define RIFF_RECOVERED_THISCALL
#endif

namespace riff_recovered {

// Original 8-byte record element.  Adjacent accepted resource-manager recovery
// shows this pair as { pool_offset, reference_count }; the vector routine only
// performs header arithmetic and never dereferences an element.
struct ResourcePair {
    int32_t pool_offset;       // +0x00
    uint32_t reference_count;  // +0x04
};
static_assert(sizeof(ResourcePair) == 8, "original element stride");

// Three-address vector header observed at [ecx], [ecx+4] and [ecx+8].
// Addresses are kept as 32-bit words so wrapping arithmetic mirrors x86 even
// when the source is inspected on a 64-bit host.
struct ResourcePairVector {
    uint32_t begin;         // _Myfirst  +0x00
    uint32_t end;           // _Mylast   +0x04
    uint32_t capacity_end;  // _Myend    +0x08

    // Original VA 0x41c4e0 (115 bytes): the Dinkumware std::vector<ResourcePair>
    // _Reserve body with _Grow_to inlined.  ECX=this, one unsigned stack count,
    // callee pops four bytes.
    void RIFF_RECOVERED_THISCALL ensure_spare(uint32_t count);

    // External tail target at original VA 0x41c5e0.  The original jumps here
    // with ECX=this and the new capacity in the stack argument.  This is an
    // integration dependency, not part of the assigned recovery extent.
    void RIFF_RECOVERED_THISCALL reallocate(uint32_t capacity);
};
static_assert(sizeof(ResourcePairVector) == 12, "three-address vector header");

// Original .rdata text at VA 0x999938, passed to the length-error import.
extern const char resource_pair_vector_length_message[];

}  // namespace riff_recovered

// Port-supplied replacement for MSVCP120 std::_Xlength_error(char const*),
// reached through the original IAT slot at VA 0x92d168.  The original call does
// not return; a port must raise or abort equivalently.
extern "C" void riff_recovered_resource_pair_length_error(const char* message);

#endif
