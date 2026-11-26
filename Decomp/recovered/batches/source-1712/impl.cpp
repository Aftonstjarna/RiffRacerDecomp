#include "impl.hpp"

namespace riff_recovered {

// Equivalent to the original's (end - begin) >> 2.  The original pointer
// difference is always a multiple of four; signed division matches the
// arithmetic shift for those values, including a reverse (negative) range, and
// the result is compared unsigned just as the original uses JB.
uint32_t RIFF_RECOVERED_THISCALL WorkerResourceList::element_count() const {
  const uintptr_t begin_address = reinterpret_cast<uintptr_t>(begin);
  const uintptr_t end_address = reinterpret_cast<uintptr_t>(end);
  const int32_t byte_count = static_cast<int32_t>(end_address - begin_address);
  return static_cast<uint32_t>(byte_count / 4);
}

// Original VA 0x59efd0..0x59f0ad.
//
// Per object:
//   state 1: call interface slot 0x08.
//            result 1 -> keep state 1.
//            result 3 -> call VA 0x5c1790, then set state 2.
//            anything else -> call interface slot 0x38 and complete with state 0.
//   state 2: call interface slot 0x20 with argument 0.
//            result 2 -> call interface slot 0x38 and complete with state 0.
//            result 1 -> call VA 0x5c1d70 (state is left to that helper).
//            anything else -> leave the object unchanged.
//   all other state values -> leave the object unchanged.
//
// The original re-reads end and begin after every object.  A helper or virtual
// callback that changes the vector therefore changes the following iteration;
// the loop is not a snapshot.  The original has no null-element check and no
// bounds check, and those limitations are preserved rather than hidden.
void RIFF_RECOVERED_THISCALL WorkerResourceList::update() {
  if (element_count() == 0) return;

  uint32_t index = 0;
  do {
    WorkerResource* const item = begin[index];
    const int32_t item_state = item->state;

    if (item_state == 1) {
      const int32_t query = item->interface.vtable->query_state(&item->interface);
      if (query == 1) {
        // Still waiting; leave state, result flags and fields untouched.
      } else if (query == 3) {
        item->begin_transfer();  // original direct call to VA 0x5c1790
        item->state = 2;         // written after the helper returns
      } else {
        const int32_t value = item->interface.vtable->result_code(&item->interface);
        item->commit_result(value);
      }
    } else if (item_state == 2) {
      const int32_t poll = item->interface.vtable->poll_transfer(&item->interface, 0);
      if (poll == 2) {
        const int32_t value = item->interface.vtable->result_code(&item->interface);
        item->commit_result(value);
      } else if (poll == 1) {
        item->continue_transfer();  // original direct call to VA 0x5c1d70
      }
    }

    ++index;
  } while (index < element_count());
}

// Original VA 0x5c1060.  The assigned routine contains inlined copies of this
// exact store sequence in both completion paths.  Keeping the order explicit
// preserves the observed side effects: saved result first, completion flag,
// result code, then state reset.
void RIFF_RECOVERED_THISCALL WorkerResource::commit_result(int32_t value) {
  saved_result = result_source;
  completed = 1;
  result = value;
  state = 0;
}

}  // namespace riff_recovered
