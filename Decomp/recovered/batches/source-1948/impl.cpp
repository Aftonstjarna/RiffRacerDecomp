#include "impl.hpp"

// Game.exe 0x429be0: differences are signed 32-bit byte offsets divided
// by 12, with truncation toward zero, then compared as unsigned counts.
// Integer address arithmetic also reproduces 32-bit subtraction wrapping.
static uint32_t count_between(const Record12* high, const Record12* low) {
    uint32_t delta = (uint32_t)(uintptr_t)high - (uint32_t)(uintptr_t)low;
    if (delta <= 0x7fffffffU) return delta / 12U;
    return 0U - ((0U - delta) / 12U);
}

void Record12Vector::ensure_spare(Record12* unused) {
    (void)unused;
    if (count_between(capacity_end, end) >= 1U) return;
    const uint32_t max_count = 0x15555555U;
    uint32_t size = count_between(end, begin);
    if (max_count - size < 1U) record12_length_error();
    uint32_t capacity = count_between(capacity_end, begin);
    uint32_t half = capacity / 2U;
    uint32_t grown = max_count - half < capacity ? 0U : capacity + half;
    uint32_t minimum = size + 1U;
    reallocate(grown < minimum ? minimum : grown);
}
