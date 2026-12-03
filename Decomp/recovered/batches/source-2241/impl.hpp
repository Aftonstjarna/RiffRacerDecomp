#ifndef RR_RECOVERED_WS_NETWORK_HTTP_HPP
#define RR_RECOVERED_WS_NETWORK_HTTP_HPP

// Readable, non-byte-matching recovery of Game.exe VA 0x59ed70
// (RVA 0x19dd70), the 119-byte constructor recovered as
// rr::recovered::wsNetworkHTTP.
//
// Evidence: direct original disassembly, the accepted fragment
// Decomp/native/network_parse_object_construct_59ed70.S, the sole caller at
// VA 0x56fb75 (after operator new(0x10) at 0x56fb5e), the destructor at
// 0x59edf0 which frees the vector at +0x04, and MSVC RTTI:
//   primary vtable 0xa05a40, vtable[-1] = 0xb73d30,
//   CompleteObjectLocator type descriptor 0xbc8e14 -> ".?AVwsNetworkHTTP@@".
// The class has a single observed 0x10-byte layout: a raw vtable identity
// word followed by a three-address vector header.  RTTI also names
// elNetworkHTTP as the base (base vtable 0xa05a58), but the constructor stores
// only the complete-object vtable and the allocation site reserves only 0x10
// bytes, so the base subobject is not separately expanded here.
//
// The original has an SEH frame and a /GS cookie load.  Those compiler-
// generated prologue/epilogue details are not reproduced here; the observable
// normal path is the vtable store, the three header stores and reserve(0x20).
//
// The vector reallocation dependency is the accepted reference
// u32-vector-reallocate (original VA 0x426800).  The port must supply an
// equivalent implementation; it is deliberately not expanded into this file.

#include <stddef.h>
#include <stdint.h>

#if defined(_MSC_VER)
#define RR_RECOVERED_THISCALL __thiscall
#elif defined(__GNUC__) && defined(__i386__)
#define RR_RECOVERED_THISCALL __attribute__((thiscall))
#else
#define RR_RECOVERED_THISCALL
#endif

namespace rr {
namespace recovered {

// Three-address header of the 4-byte-element vector at object +0x04.
// begin/end/capacity_end are raw 32-bit addresses because the original does
// all pointer arithmetic modulo 2^32.
struct U32Vector {
    uint32_t begin;         // +0x00
    uint32_t end;           // +0x04
    uint32_t capacity_end;  // +0x08

    // Integration dependency, original VA 0x426800 (accepted reference
    // "u32-vector-reallocate"): thiscall, one stack argument, RET 4.
    // It allocates new_capacity elements, moves the live range, frees the old
    // block through the imported operator delete and retargets the header.
    void RR_RECOVERED_THISCALL reallocate(uint32_t new_capacity);
};

static_assert(offsetof(U32Vector, begin) == 0x00, "vector begin offset");
static_assert(offsetof(U32Vector, end) == 0x04, "vector end offset");
static_assert(offsetof(U32Vector, capacity_end) == 0x08,
              "vector capacity offset");
static_assert(sizeof(U32Vector) == 0x0c, "vector header size");

// Observed wsNetworkHTTP prefix.  The original class is polymorphic, but its
// virtual functions are outside this recovery scope, so the Windows vtable
// identity is represented as ordinary data instead of a native Linux vtable.
// The element type behind the vector is also unresolved; only the 4-byte
// element stride is observed by the constructor.
class wsNetworkHTTP {
public:
    static const uint32_t kPrimaryVtable = 0xa05a40u;

    uint32_t vtable_identity;  // +0x00, original vtable 0xa05a40
    U32Vector items;           // +0x04, pointer vector, element stride 4

    // Idiomatic constructor for a native port.  It performs exactly the same
    // observable initialization as the original constructor.
    wsNetworkHTTP();

    // The original entry point.  Modelled as a member returning this because
    // the MSVC constructor ABI leaves this in EAX and the sole caller
    // (VA 0x56fb75) stores that return value.  The C++ constructor above
    // delegates here so both entry styles share one body.
    wsNetworkHTTP* RR_RECOVERED_THISCALL construct();
};

static_assert(offsetof(wsNetworkHTTP, vtable_identity) == 0x00,
              "vtable identity offset");
static_assert(offsetof(wsNetworkHTTP, items) == 0x04, "vector member offset");
static_assert(sizeof(wsNetworkHTTP) == 0x10, "observed object size");

}  // namespace recovered
}  // namespace rr

#endif
