#include "impl.hpp"
#ifdef _MSC_VER
#include <emmintrin.h>
#include <intrin.h>
#pragma intrinsic(_ReadWriteBarrier)
typedef __m128i CopyBlock;
static CopyBlock read_block(const unsigned char* p) {
    _ReadWriteBarrier();
    CopyBlock v = _mm_loadu_si128(reinterpret_cast<const __m128i*>(p));
    _ReadWriteBarrier();
    return v;
}
static void write_block(unsigned char* p, CopyBlock v) {
    _ReadWriteBarrier();
    _mm_storeu_si128(reinterpret_cast<__m128i*>(p), v);
    _ReadWriteBarrier();
}
#else
typedef long long CopyBlock __attribute__((vector_size(16), aligned(1), may_alias));
static CopyBlock read_block(const unsigned char* p) {
    return *reinterpret_cast<const volatile CopyBlock*>(p);
}
static void write_block(unsigned char* p, CopyBlock v) {
    *reinterpret_cast<volatile CopyBlock*>(p) = v;
}
#endif

// 0x427010 zeroes all twelve words before three sequential 16-byte
// load/store pairs. This order matters when records overlap or coincide.
static void copy_member(uint32_t* out, const uint32_t* in) {
    volatile uint32_t* words = out;
    for (unsigned i = 0; i != 12; ++i) words[i] = 0;
    unsigned char* d = reinterpret_cast<unsigned char*>(out);
    const unsigned char* s = reinterpret_cast<const unsigned char*>(in);
    for (unsigned i = 0; i != 48; i += 16) {
        CopyBlock v = read_block(s + i);
        write_block(d + i, v);
    }
}

GraphicsRecord68* RECORD_FASTCALL graphics_record68_copy_range(
    const GraphicsRecord68* begin, const GraphicsRecord68* end,
    GraphicsRecord68* destination) {
    // Integer address arithmetic also represents the original's null first
    // destination: after skipping it, the next address is 0x44.
    uintptr_t src = reinterpret_cast<uintptr_t>(begin);
    const uintptr_t limit = reinterpret_cast<uintptr_t>(end);
    uintptr_t dst = reinterpret_cast<uintptr_t>(destination);
    while (src != limit) {
        if (dst != 0) {
            const GraphicsRecord68* from = reinterpret_cast<const GraphicsRecord68*>(src);
            GraphicsRecord68* to = reinterpret_cast<GraphicsRecord68*>(dst);
            to->head = from->head;
            copy_member(to->member, from->member);
            to->tail[0] = from->tail[0];
            to->tail[1] = from->tail[1];
            to->tail[2] = from->tail[2];
            to->tail[3] = from->tail[3];
        }
        src += 68;
        dst += 68;
    }
    return reinterpret_cast<GraphicsRecord68*>(dst);
}
