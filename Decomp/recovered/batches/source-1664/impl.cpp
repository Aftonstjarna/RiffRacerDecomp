#include "impl.hpp"

// Game.exe VA 0x5614e0..0x561576, RVA 0x1614e0, 150 bytes.  This is
// vector<WideEntry>::push_back(WideEntry&&) for a 28-byte record.
//
// ECX is the vector header, the single stack argument is the element to
// move, and the routine returns with RET 4.  If the argument lies in the
// current [begin,end) storage, the original remembers its element index
// before a possible reallocation and then takes the source from the same
// index in the new allocation.  An argument outside that range is used
// directly.  Growth happens only when end is exactly capacity_end; the
// original passes the old end value to ensure_spare but that helper does
// not inspect it.
//
// The original writes the destination's leading word, then move-constructs
// only its 24-byte wide string.  It never assigns the whole record and it
// advances end by exactly 28 bytes.  If the reloaded end is zero the write
// and helper call are skipped and only end += 28 occurs.
//
// Signed division by 28 reproduces the original magic-multiply sequence,
// including its truncation toward zero.  Address arithmetic is deliberately
// 32-bit and wraps like the original.
namespace {

inline uint32_t address_of(const void* pointer) {
    return static_cast<uint32_t>(reinterpret_cast<uintptr_t>(pointer));
}

inline WideEntry* entry_at(uint32_t address) {
    return reinterpret_cast<WideEntry*>(static_cast<uintptr_t>(address));
}

} // namespace

void RIFF_THISCALL WideEntryVector::append(WideEntry& value) {
    const uint32_t argument = address_of(&value);
    const uint32_t old_begin = begin;
    const uint32_t old_end = end;

    // Unsigned address comparisons, exactly as in the original.
    const bool argument_is_element =
        argument < old_end && argument >= old_begin;

    uint32_t element_index = 0;
    if (argument_is_element) {
        const int32_t byte_offset =
            static_cast<int32_t>(argument - old_begin);
        element_index = static_cast<uint32_t>(byte_offset / 28);
    }

    if (old_end == capacity_end) {
        // The original pushes ECX (the old end address) before selecting
        // ECX=this.  ensure_spare ignores that argument.
        ensure_spare(old_end);
    }

    // The helper may have replaced begin/end; reload both like the original.
    const uint32_t current_begin = begin;
    const uint32_t current_end = end;

    if (current_end == 0) {
        end += 28u;
        return;
    }

    WideEntry* const destination = entry_at(current_end);
    WideEntry* const source = argument_is_element
        ? entry_at(current_begin + element_index * 28u)
        : &value;

    destination->leading = source->leading;
    destination->name.move_construct_from(source->name);
    // The original performs this read-modify-write after the helper call.
    end += 28u;
}
