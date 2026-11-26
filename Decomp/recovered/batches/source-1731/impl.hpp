#ifndef RIFF_REQUEST_RESOURCE_VECTOR_HPP
#define RIFF_REQUEST_RESOURCE_VECTOR_HPP

#include <stdint.h>

#ifdef _MSC_VER
#define RIFF_THISCALL __thiscall
#else
#define RIFF_THISCALL __attribute__((thiscall))
#endif

// Original request-resource pointer vector header at [ecx], [ecx+4] and
// [ecx+8].  The element record is 40 bytes; its ten dwords are opaque here.
// All three fields are 32-bit addresses, because the original performs the
// pointer arithmetic modulo 2^32.
struct RequestResourceVector {
    uint32_t begin;         // first element
    uint32_t end;           // one past the last live element
    uint32_t capacity_end;  // one past the last allocated element slot

    // Original VA 0x52c880..0x52c90f (143 bytes), the first half of the
    // registered 290-byte request-resource-vector-reallocate extent.
    // ECX is the header and the single stack argument is the requested
    // element capacity.  RET 4 discards it.
    void RIFF_THISCALL reallocate(uint32_t capacity);

    // Original VA 0x52c910..0x52c99f (143 bytes), the second half of the
    // same registered extent.  The original callers pass the current end
    // address, but this routine does not read that stack word.  It is kept
    // to model the observed ABI.
    void RIFF_THISCALL ensure_spare(uint32_t unused_end_argument);
};

// Port integration dependencies reached by absolute import/helper addresses
// in the original code.  They are supplied by the integrating program or by
// the test harness; this recovered scope does not expand into their bodies.
//
//   request_resource_allocate       IAT 0x92d4b4, cdecl operator new
//   request_resource_deallocate     IAT 0x92d4b0, cdecl operator delete
//   request_resource_bad_alloc      IAT 0x92d164, std::_Xbad_alloc (no args)
//   request_resource_length_error   IAT 0x92d168, std::_Xlength_error(char*)
//   request_resource_move_range     original VA 0x52c9b0, a 40-byte range copy
//
// The original bad-allocation and length-error imports do not return.  They
// are declared as ordinary functions so tests can observe the instruction
// fall-through with controlled callbacks; a real port must terminate or throw
// there.  The range-copy helper uses ECX and EDX for the two range ends, a
// caller-cleaned stack destination, and returns the advanced destination.
extern "C" uint32_t request_resource_allocate(uint32_t byte_count);
extern "C" void request_resource_deallocate(uint32_t address);
extern "C" void request_resource_bad_alloc();
extern "C" void request_resource_length_error(const char* message);
extern "C" uint32_t request_resource_move_range(uint32_t first, uint32_t last,
                                                 uint32_t destination);

#endif
