#include "impl.hpp"

namespace riff {

namespace {
// The original miss/non-string path returns the literal at VA 0x9998bc, a
// zero byte in .rdata immediately before the "generic" string.  That address
// is a link-time property of the original executable, not portable game
// behavior.  The recovered source returns one stable empty C string instead.
const char kEmptyJsonString[1] = { 0 };
} // namespace

const char* RIFF_THISCALL JsonDocument::get_string(const char* path) const {
    // Original instruction flow:
    //   push [ebp+8]; call 0x5d0d00       ; find(path), ECX still this
    //   test eax,eax; jz empty
    //   cmp dword [eax],2; jne empty
    //   mov eax,[eax+4]; ret 4
    //   empty: mov eax,0x9998bc; ret 4
    // There is no null/type check on the document itself beyond whatever the
    // out-of-scope lookup performs, and no check of the returned string.
    const JsonValue* value = find(path);
    if (value == 0) return kEmptyJsonString;
    if (value->type != 2) return kEmptyJsonString;
    return value->payload.string;
}

} // namespace riff
