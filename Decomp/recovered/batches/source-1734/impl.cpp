#include "impl.hpp"

namespace riff_recovered {
namespace {

// The original uses pointer subtraction followed by an arithmetic shift.  Keep
// the same 32-bit signed result instead of relying on unrelated pointer types.
int32_t vector16_count(const ResourceVector16& vector) {
  const uintptr_t byte_difference =
      reinterpret_cast<uintptr_t>(vector.end) -
      reinterpret_cast<uintptr_t>(vector.begin);
  return static_cast<int32_t>(byte_difference) >> 1;
}

int32_t record_vector_count(const ResourceVector8& vector) {
  const uintptr_t byte_difference =
      reinterpret_cast<uintptr_t>(vector.end) -
      reinterpret_cast<uintptr_t>(vector.begin);
  return static_cast<int32_t>(byte_difference) >> 3;
}

// Original growth expression: lea index+8; and 0xfffffff8.
uint32_t rounded_growth_capacity(int32_t index) {
  return (static_cast<uint32_t>(index) + 8u) & 0xfffffff8u;
}

ResourceRecord* record_at(ResourceRecord* base, uint32_t index) {
  const uintptr_t byte_offset = static_cast<uintptr_t>(index * 8u);
  return reinterpret_cast<ResourceRecord*>(
      reinterpret_cast<uintptr_t>(base) + byte_offset);
}

int16_t* u16_at(int16_t* base, uint32_t index) {
  const uintptr_t byte_offset = static_cast<uintptr_t>(index * 2u);
  return reinterpret_cast<int16_t*>(
      reinterpret_cast<uintptr_t>(base) + byte_offset);
}

}  // namespace

// Original VA 0x41BF60..0x41C08B (RET 4 included).
//
// Sequence:
//   1. slot = old live_records; publish live_records = old + 1 (16-bit wrap);
//      raise max_records when the new 16-bit value compares greater signed.
//   2. If slot is not below the records-vector size, grow records to
//      round_up(slot+8, 8) and resize slot_to_handle to the same size with -1.
//   3. Bounds-check the record slot, then copy the source descriptor unless the
//      source address is the destination record itself.
//   4. Pop a free handle when the stack is nonempty, otherwise take the fresh
//      counter and grow handle_to_slot to round_up(handle+8, 8) when needed.
//   5. Publish handle_to_slot[handle] = slot and slot_to_handle[slot] = handle,
//      then return the sign-extended handle.
//
// The original helper calls at 0x41C3A0/0x41C300/0x426BE0/0x426A30 are
// dependency interfaces in this reconstruction; SEH/cookie mechanics are not
// present in this particular routine.
int32_t RIFF_RECOVERED_THISCALL
ResourceManager::insert(const ResourceRecord* source) {
  const uint16_t old_record_count = live_records;
  const int16_t slot = static_cast<int16_t>(old_record_count);
  const uint16_t new_record_count =
      static_cast<uint16_t>(static_cast<uint32_t>(old_record_count) + 1u);

  live_records = new_record_count;
  if (static_cast<int16_t>(new_record_count) >
      static_cast<int16_t>(max_records)) {
    max_records = new_record_count;
  }

  if (!(slot < record_vector_count(records))) {
    const int32_t new_capacity =
        static_cast<int32_t>(rounded_growth_capacity(slot));
    riff_recovered_record_vector_resize(&records, new_capacity);
    riff_recovered_u16_vector_resize(&slot_to_handle, new_capacity,
                                     static_cast<int16_t>(-1));
  }

  if (!(static_cast<uint32_t>(record_vector_count(records)) >
        static_cast<uint32_t>(static_cast<int32_t>(slot)))) {
    riff_recovered_bounds_failure();
  }

  ResourceRecord* const destination =
      record_at(records.begin, static_cast<uint32_t>(static_cast<int32_t>(slot)));

  if (source != destination) {
    if (destination->pool_offset != 0) {
      riff_recovered_pool_slot_release(destination);
    }

    const unsigned char* const arena = riff_recovered_pool_arena;
    const uintptr_t text_address =
        reinterpret_cast<uintptr_t>(arena) + static_cast<uintptr_t>(4u) +
        static_cast<uintptr_t>(static_cast<uint32_t>(source->pool_offset));
    riff_recovered_pool_string_allocate(
        destination, reinterpret_cast<const char*>(text_address));
  }

  // The original re-reads the source descriptor after the pool helper call.
  destination->reference_count = source->reference_count;

  int32_t handle = 0;
  if (vector16_count(free_handles) != 0) {
    int16_t* const new_end = free_handles.end - 1;
    handle = static_cast<int32_t>(*new_end);
    free_handles.end = new_end;
  } else {
    const uint16_t fresh_bits = next_fresh_handle;
    handle = static_cast<int32_t>(static_cast<int16_t>(fresh_bits));
    next_fresh_handle =
        static_cast<uint16_t>(static_cast<uint32_t>(fresh_bits) + 1u);

    if (!(handle < vector16_count(handle_to_slot))) {
      const int32_t new_capacity =
          static_cast<int32_t>(rounded_growth_capacity(handle));
      riff_recovered_u16_vector_resize(&handle_to_slot, new_capacity,
                                       static_cast<int16_t>(-1));
    }
  }

  if (!(static_cast<uint32_t>(vector16_count(handle_to_slot)) >
        static_cast<uint32_t>(handle))) {
    riff_recovered_bounds_failure();
  }
  *u16_at(handle_to_slot.begin, static_cast<uint32_t>(handle)) = slot;

  if (!(static_cast<uint32_t>(vector16_count(slot_to_handle)) >
        static_cast<uint32_t>(static_cast<int32_t>(slot)))) {
    riff_recovered_bounds_failure();
  }
  *u16_at(slot_to_handle.begin,
          static_cast<uint32_t>(static_cast<int32_t>(slot))) =
      static_cast<int16_t>(handle);

  return handle;
}

}  // namespace riff_recovered

