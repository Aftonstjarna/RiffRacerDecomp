#include "impl.hpp"

// VA 0x429b50, x86 thiscall. 0x429be0 chooses a capacity sufficient for
// the current contents; other callers include 0x4275de and 0x490caf.
// The copy helper at 0x42bb40 copies three words per record and does not
// consult capacity. It skips a write when its current destination is null.
void Record12Vector::reallocate(uint32_t capacity) {
    Record12 *replacement = 0;
    if (capacity != 0) {
        if (capacity <= 0x15555555u)
            replacement = static_cast<Record12 *>(record12_allocate(capacity * 12u));
        if (!replacement)
            record12_allocation_failure();
    }
    Record12 *source = begin;
    uintptr_t destination = reinterpret_cast<uintptr_t>(replacement);
    while (source != end) {
        if (destination)
            *reinterpret_cast<Record12 *>(destination) = *source;
        ++source;
        destination += 12u;
    }
    // Original x86 subtracts the pointer bit patterns as a signed 32-bit byte
    // distance and divides by 12, truncating toward zero.
    const uint32_t distance_bits = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(end)) -
                                   static_cast<uint32_t>(reinterpret_cast<uintptr_t>(begin));
    const int32_t distance = static_cast<int32_t>(distance_bits);
    const int32_t count = distance / 12;
    if (begin)
        record12_deallocate(begin);
    begin = replacement;
    // These integer calculations also preserve the zero-capacity null case and
    // x86 wraparound if the failure hook unexpectedly returns.
    const uintptr_t address = reinterpret_cast<uintptr_t>(replacement);
    capacity_end = reinterpret_cast<Record12 *>(address + capacity * 12u);
    end = reinterpret_cast<Record12 *>(address + static_cast<uint32_t>(count) * 12u);
}
