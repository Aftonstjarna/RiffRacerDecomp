#include "impl.hpp"

namespace riff_recovered {

// Original VA 0x418010..0x4180e2 inclusive.
//
// Recovered control flow:
//   1. this->index = -1 unconditionally.
//   2. A null name or a name whose first byte is NUL returns immediately.
//   3. Normalize the name into a temporary narrow string.
//   4. lookup(normalized) returns a non-negative handle on a hit.  Every
//      negative return, not only -1, falls through to insertion.
//   5. insertion returns the handle to store; it is not range-checked again.
//   6. Fetch the manager, sign-extend the int16 map entry at
//      manager->index_map[handle], compute record + slot*8, and increment the
//      dword at record+4.  The original uses 32-bit, wrapping address
//      arithmetic here, including for unusual negative values.
//   7. Release the temporary heap buffer (capacity >= 16) after the reference
//      count update.  The SSO form makes no release call.
//
// The original also registers and removes an FS:[0] exception frame and
// performs a stack-cookie check.  Those are toolchain/SEH mechanics rather than
// resource behavior; they are deliberately not reproduced in portable C++.
ResourceNameHandle* RIFF_RECOVERED_THISCALL
ResourceNameHandle::construct(const char* name) {
  index = -1;
  if (name == 0 || name[0] == '\0') {
    return this;
  }

  NarrowString32 temporary;
  riff_recovered_resource_name_normalize(&temporary, name);

  int32_t resolved = riff_recovered_resource_name_lookup(temporary.c_str());
  if (resolved < 0) {
    // The original recomputes c_str() for the insertion call.
    resolved = riff_recovered_resource_name_insert(temporary.c_str());
  }

  index = resolved;

  ResourceManager32* manager = riff_recovered_resource_manager_get();

  // movsx ecx, word ptr [map + handle*2]
  const uintptr_t map_address = reinterpret_cast<uintptr_t>(manager->index_map) +
      static_cast<uint32_t>(resolved) * 2u;
  const int32_t slot = static_cast<int16_t>(
      *reinterpret_cast<const int16_t*>(map_address));

  // inc dword ptr [records + slot*8 + 4]
  const uintptr_t record_address = reinterpret_cast<uintptr_t>(manager->records) +
      static_cast<uint32_t>(slot) * 8u;
  uint32_t* reference_count = reinterpret_cast<uint32_t*>(record_address + 4u);
  ++*reference_count;

  if (temporary.capacity >= 16) {
    riff_recovered_release_temporary(*reinterpret_cast<void**>(temporary.storage));
  }

  return this;
}

}  // namespace riff_recovered
