#ifndef RIFF_JSON_TYPED_ACCESSOR_HPP
#define RIFF_JSON_TYPED_ACCESSOR_HPP

#include <stdint.h>
#include <stddef.h>

// MSVC uses __thiscall as a keyword; GCC i386 spells the same ABI as an
// attribute.  On non-i386 targets the distinction is dropped so that the
// recovered source still compiles as an ordinary portable member method.
#if defined(_MSC_VER)
#  if defined(_M_IX86)
#    define RIFF_THISCALL __thiscall
#  else
#    define RIFF_THISCALL
#  endif
#elif defined(__i386__)
#  define RIFF_THISCALL __attribute__((thiscall))
#else
#  define RIFF_THISCALL
#endif

namespace riff {

// Original Game.exe JSON DOM value.  The 36-byte target at VA 0x5d0e90
// reads only:
//   +0x00  int32 type      (2 means string)
//   +0x04  union payload   (the string branch reads the 32-bit char pointer)
// The +0x08 string length is present in the original parser (see
// 0x5d1c37..0x5d1c73, which stores the malloc'd buffer at +4 and the byte
// length at +8) but this accessor never reads or exposes it.
//
// The layout is the 32-bit original layout.  A native 64-bit port cannot use
// it as a drop-in in-memory representation; translate the fields explicitly.
struct JsonValue {
    int32_t type;
    union Payload {
        const char* string;
        float number;
        uint32_t raw;
    } payload;
    uint32_t length;
};

// Minimal recovered prefix of the class whose first member is the root object
// pointer.  The original 0x5d0d00 lookup method begins with "mov eax,[ecx]"
// and walks objects/arrays from that root; the target passes its incoming ECX
// (this) straight through to that method.  The original object may have more
// fields after +0; the target never touches them, so this is a prefix model,
// not a claimed complete class layout.
struct JsonObject;

struct JsonDocument {
    JsonObject* root;

    // Out-of-scope dependency, original VA 0x5d0d00 (RVA 0x1d0d00): a
    // thiscall member taking the slash-separated path string in the single
    // stack slot and returning a JsonValue* or null.  It is not recovered
    // here.  A port must supply the equivalent JSON lookup; the behavioral
    // harness supplies a controlled double.
    const JsonValue* RIFF_THISCALL find(const char* path) const;

    // Original VA 0x5d0e90 (RVA 0x1d0e90), 36 bytes, thiscall plus one
    // caller-cleaned stack pointer (RET 4), EAX return.  Returns the payload
    // pointer only for exactly tag 2; otherwise returns the original empty
    // C-string literal at VA 0x9998bc.  It performs no writes and does not
    // validate the payload pointer or the path.
    const char* RIFF_THISCALL get_string(const char* path) const;
};

#if defined(__i386__) || defined(_M_IX86)
static_assert(sizeof(void*) == 4, "original JSON pointer width");
static_assert(sizeof(JsonValue) == 12, "original JSON value size");
static_assert(offsetof(JsonValue, type) == 0, "JSON type at +0");
static_assert(offsetof(JsonValue, payload) == 4, "JSON payload at +4");
static_assert(offsetof(JsonValue, length) == 8, "JSON string length at +8");
static_assert(offsetof(JsonDocument, root) == 0, "document root at +0");
#endif

} // namespace riff

#endif
