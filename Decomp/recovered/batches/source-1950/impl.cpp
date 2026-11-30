#include "impl.hpp"
#if defined(__GNUC__) && !defined(_MSC_VER)
#define _MM_MALLOC_H_INCLUDED
#endif
#include <emmintrin.h>

void Record20Array::reallocate(uint32_t capacity) {
    unsigned char* replacement = 0;
    if (capacity != 0) {
        if (capacity <= 0x0cccccccu)
            replacement = static_cast<unsigned char*>(record20_allocate(capacity * 20u));
        if (!replacement)
            record20_bad_alloc();
    }

    // Helper at 0x4b3e80 advances by 20 until source equals end; a null
    // destination skips only that iteration, not the rest of the range.
    uintptr_t source = reinterpret_cast<uintptr_t>(begin);
    const uintptr_t limit = reinterpret_cast<uintptr_t>(end);
    uintptr_t destination = reinterpret_cast<uintptr_t>(replacement);
    while (source != limit) {
        if (destination) {
            const __m128i first = _mm_loadu_si128(reinterpret_cast<const __m128i*>(source));
            _mm_storeu_si128(reinterpret_cast<__m128i*>(destination), first);
            unsigned char tail[4];
            for (unsigned i = 0; i != 4; ++i)
                tail[i] = reinterpret_cast<const unsigned char*>(source)[16 + i];
            for (unsigned i = 0; i != 4; ++i)
                reinterpret_cast<unsigned char*>(destination)[16 + i] = tail[i];
        }
        source += 20;
        destination += 20;
    }

    // The x86 original performs a signed 32-bit byte difference divided by 20.
    const uint32_t difference = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(end)) -
                                static_cast<uint32_t>(reinterpret_cast<uintptr_t>(begin));
    const int32_t signed_difference = difference <= 0x7fffffffu ?
        static_cast<int32_t>(difference) : -1 - static_cast<int32_t>(~difference);
    const int32_t count = signed_difference / 20;
    if (begin)
        record20_deallocate(begin);
    const uintptr_t base = reinterpret_cast<uintptr_t>(replacement);
    begin = replacement;
    capacity_end = reinterpret_cast<unsigned char*>(base + static_cast<uintptr_t>(capacity * 20u));
    const intptr_t used_bytes = static_cast<intptr_t>(count) * 20;
    end = reinterpret_cast<unsigned char*>(base + static_cast<uintptr_t>(used_bytes));
}
