#include "impl.hpp"

namespace {
// Integer address arithmetic reproduces the original 32-bit wrapping pointer
// calculations without invoking C++ pointer-subtraction rules across objects.
static uintptr_t address(const void* p) { return reinterpret_cast<uintptr_t>(p); }
static unsigned char* ptr(uintptr_t a) { return reinterpret_cast<unsigned char*>(a); }

// Preserve each original load/store group when source and destination overlap.
// Volatile accesses also prevent reordering the constructor's zeroing and copy.
static void copy_word(unsigned char* dst, const unsigned char* src) {
    unsigned char tmp[4];
    for (unsigned i = 0; i != 4; ++i) tmp[i] = static_cast<const volatile unsigned char*>(src)[i];
    for (unsigned i = 0; i != 4; ++i) static_cast<volatile unsigned char*>(dst)[i] = tmp[i];
}
static void copy_block16(unsigned char* dst, const unsigned char* src) {
    unsigned char tmp[16];
    for (unsigned i = 0; i != 16; ++i) tmp[i] = static_cast<const volatile unsigned char*>(src)[i];
    for (unsigned i = 0; i != 16; ++i) static_cast<volatile unsigned char*>(dst)[i] = tmp[i];
}
static void copy_slots(uintptr_t src, uintptr_t end, uintptr_t dst) {
    while (src != end) {
        if (dst) copy_block16(ptr(dst), ptr(src));
        src += 16;
        dst += 16;
    }
}
static void copy_records(uintptr_t src, uintptr_t end, uintptr_t dst) {
    while (src != end) {
        if (dst) {
            copy_word(ptr(dst), ptr(src));
            // 0x427010 writes twelve zero words before its three 16-byte copies.
            for (unsigned i = 0; i != 48; ++i) static_cast<volatile unsigned char*>(ptr(dst + 4))[i] = 0;
            for (unsigned i = 0; i != 48; i += 16) copy_block16(ptr(dst + 4 + i), ptr(src + 4 + i));
            for (unsigned i = 52; i != 68; i += 4) copy_word(ptr(dst + i), ptr(src + i));
        }
        src += 68;
        dst += 68;
    }
}
static unsigned char* allocate_storage(uint32_t count, uint32_t stride, uint32_t max_count) {
    unsigned char* result = 0;
    if (count) {
        if (count <= max_count) result = static_cast<unsigned char*>(graphics_vector_new(count * stride));
        if (!result) graphics_vector_allocation_failure();
    }
    return result;
}
}

void GraphicsSlot16Vector::allocate(uint32_t count) {
    unsigned char* storage = allocate_storage(count, 16, 0x0fffffffu);
    copy_slots(address(begin), address(end), address(storage));
    const uintptr_t old_begin = address(begin);
    const uint32_t old_bytes = static_cast<uint32_t>(address(end) - old_begin);
    if (begin) graphics_vector_delete(begin);
    end = ptr(address(storage) + (old_bytes & 0xfffffff0u));
    capacity_end = ptr(address(storage) + static_cast<uint32_t>(count * 16u));
    begin = storage;
}
void GraphicsRecord68Vector::allocate(uint32_t count) {
    unsigned char* storage = allocate_storage(count, 68, 0x03c3c3c3u);
    copy_records(address(begin), address(end), address(storage));
    const uintptr_t old_begin = address(begin);
    const uint32_t difference = static_cast<uint32_t>(address(end) - old_begin);
    // x86 treats the difference as signed and truncates the quotient toward zero.
    const bool negative = (difference & 0x80000000u) != 0;
    const uint32_t magnitude = negative ? 0u - difference : difference;
    const uint32_t quotient = magnitude / 68u;
    const uint32_t used = negative ? 0u - quotient : quotient;
    if (begin) graphics_vector_delete(begin);
    begin = storage;
    capacity_end = ptr(address(storage) + static_cast<uint32_t>(count * 68u));
    end = ptr(address(storage) + used * 68u);
}
