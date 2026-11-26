#include "impl.hpp"

// Game.exe 0x4b2f50..0x4b2f93, cdecl, three stack arguments, no this object.
//
// The wrapper first measures the NUL-terminated input text. It then forwards
// the unchanged text pointer and the measured 32-bit length to the existing
// range-append member at 0x442170 with ECX = source. Finally it move-constructs
// the returned string into output through 0x416af0 and returns output.
//
// The scan happens before the append call, including when text aliases source.
// Empty text is measured as zero bytes and appended as a no-op by the range
// helper. The helper's return value, not the source argument, feeds the move
// construction. No object fields are accessed by this wrapper itself.
NarrowString* narrow_string_assign_cstr(NarrowString* output,
                                        NarrowString* source,
                                        const char* text) {
    uint32_t count = 0;
    if (*text != '\0') {
        const char* end = text;
        do {
            ++end;
        } while (*end != '\0');
        count = static_cast<uint32_t>(end - text);
    }

    NarrowString* appended = source->append_range(text, count);
    output->move_construct(appended);
    return output;
}
