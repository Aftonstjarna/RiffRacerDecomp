#include "impl.hpp"

// 0x536030, with transfer semantics from helper 0x44f890. The source is
// mutable: heap ownership is moved, not copied. Valid objects are distinct
// and non-overlapping, except for the explicit self-assignment case.
WideString* RIFF_THISCALL WideString::move_assign(WideString* source) {
    if (this == source)
        return this;

    if (capacity >= 8)
        wide_string_delete(storage.heap_text);
    capacity = 7;
    length = 0;
    storage.inline_text[0] = 0;

    if (source->capacity < 8) {
        // The helper computes the count using 32-bit unsigned arithmetic and
        // skips memmove only when length+1 wraps to zero. With valid inline
        // strings this includes the terminator and fits the inline buffer.
        uint32_t count = source->length + 1u;
        if (count != 0) {
            uint32_t bytes = count * 2u;
            unsigned char* dst = reinterpret_cast<unsigned char*>(&storage);
            const unsigned char* src = reinterpret_cast<const unsigned char*>(&source->storage);
            for (uint32_t i = 0; i < bytes; ++i)
                dst[i] = src[i];
        }
    } else {
        storage.heap_text = source->storage.heap_text;
        source->storage.heap_text = 0;
    }
    length = source->length;
    capacity = source->capacity;
    source->capacity = 7;
    source->length = 0;
    source->storage.inline_text[0] = 0;
    return this;
}
