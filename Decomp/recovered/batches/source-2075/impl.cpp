#include "impl.hpp"

// VA 0x44b9a0, MSVC x86 thiscall; caller supplies one record pointer.
// The growth policy and allocation are external at 0x44bd30.
void UiOwnedRecords::append(const UiOwnedRecord *source)
{
    uintptr_t src = reinterpret_cast<uintptr_t>(source);
    uintptr_t first = reinterpret_cast<uintptr_t>(begin);
    uintptr_t last = reinterpret_cast<uintptr_t>(end);
    bool internal = src >= first && src < last;
    int32_t index = 0;
    if (internal) {
        // The machine divides a signed 32-bit byte difference by 20.
        index = static_cast<int32_t>(static_cast<uint32_t>(src - first)) / 20;
    }
    if (end == capacity_end)
        ensure_spare(end);
    if (internal) {
        uintptr_t rebased = reinterpret_cast<uintptr_t>(begin) +
            static_cast<uint32_t>(index * 20);
        source = reinterpret_cast<const UiOwnedRecord *>(rebased);
    }
    UiOwnedRecord *destination = end;
    if (destination) {
        destination->object = source->object;
        if (destination->object) {
            const uint8_t *object = static_cast<const uint8_t *>(destination->object);
            const int32_t *table = *reinterpret_cast<const int32_t *const *>(object);
            int32_t displacement = table[1];
            uint32_t *count = reinterpret_cast<uint32_t *>(
                const_cast<uint8_t *>(object) + displacement + 4);
            ++*count;
        }
        destination->word4 = source->word4;
        destination->word8 = source->word8;
        destination->word12 = source->word12;
        destination->flag16 = source->flag16;
    }
    // Preserve the original's 32-bit address arithmetic even for null end.
    end = reinterpret_cast<UiOwnedRecord *>(reinterpret_cast<uintptr_t>(end) + 20);
}
