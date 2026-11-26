#ifndef HTTP_CONNECTION_RESET_IMPL_HPP
#define HTTP_CONNECTION_RESET_IMPL_HPP

#include <stdint.h>
#include <stddef.h>

// Calling-convention spelling for the original 32-bit MSVC member method.
// GCC/clang on i386 use the equivalent thiscall attribute; other targets fall
// back to the natural member-function convention for portable inspection.
#if defined(_MSC_VER)
#define HTTP_RESET_THISCALL __thiscall
#elif defined(__i386__)
#define HTTP_RESET_THISCALL __attribute__((thiscall))
#else
#define HTTP_RESET_THISCALL
#endif

// Partial, offset-exact view of the original HTTP connection object used by
// http-connection-reset (Game.exe VA 0x5c1060, RVA 0x1c1060, 42 bytes).
//
// Only the members this routine reads/writes are named. Everything else is
// represented by reserved byte spans so the offsets stay exact; the real
// object is larger than this view (the response parser also accesses +0xbc,
// +0xc8, +0xcc and +0xd8), so this type must only be used as a view over
// valid object storage. Field meanings below +0xd8 are inferred from the
// response-parser caller and remain provisional.
struct HttpConnection {
    // Unrecovered leading members.
    unsigned char reserved_00_63[0x64];

    // +0x64: parser sets this word to 1 on one success path and 0 on the
    // remaining/reset paths. The exact state meaning is not established.
    uint32_t state_64;

    // Unrecovered members between the state word and the input buffer.
    unsigned char reserved_68_bf[0xc0 - 0x68];

    // +0xc0..+0xc8: three-pointer input/response byte buffer. The parser
    // treats +0xc0 as begin, +0xc4 as the current end/cursor, and +0xc8 as
    // the allocation end. This routine empties the buffer by requeueing the
    // cursor to begin; it does not free or rewrite the storage.
    uint32_t buffer_begin_c0;
    uint32_t buffer_cursor_c4;
    uint32_t buffer_capacity_c8;

    // Unrecovered members between the buffer and the completion flag.
    unsigned char reserved_cc_cf[0xd0 - 0xcc];

    // +0xd0: one-byte completion/reset flag. The parser clears it on its
    // success path and this reset sets it to 1; the name is provisional.
    uint8_t flag_d0;

    // Unrecovered padding between flag and recorded value.
    unsigned char reserved_d1_d3[0xd4 - 0xd1];

    // +0xd4: recorded status/error word. The parser stores -1 (or a value
    // returned through vtable slot +0x38) on its error paths; this reset
    // stores the caller-supplied word and overwrites any previous value.
    uint32_t value_d4;

    // Original thiscall method: ECX = this, one dword stack argument, callee
    // pops the argument (ret 4). No return value is part of the contract; the
    // original EAX happens to retain the argument, but no inspected caller
    // consumes it.
    void HTTP_RESET_THISCALL reset(uint32_t value);
};

// The layout must be identical for GCC and MSVC on 32-bit targets.
static_assert(offsetof(HttpConnection, state_64) == 0x64,
              "state_64 must stay at +0x64");
static_assert(offsetof(HttpConnection, buffer_begin_c0) == 0xc0,
              "buffer_begin_c0 must stay at +0xc0");
static_assert(offsetof(HttpConnection, buffer_cursor_c4) == 0xc4,
              "buffer_cursor_c4 must stay at +0xc4");
static_assert(offsetof(HttpConnection, buffer_capacity_c8) == 0xc8,
              "buffer_capacity_c8 must stay at +0xc8");
static_assert(offsetof(HttpConnection, flag_d0) == 0xd0,
              "flag_d0 must stay at +0xd0");
static_assert(offsetof(HttpConnection, value_d4) == 0xd4,
              "value_d4 must stay at +0xd4");
static_assert(sizeof(HttpConnection) == 0xd8,
              "partial object view must end at +0xd8");

#endif
