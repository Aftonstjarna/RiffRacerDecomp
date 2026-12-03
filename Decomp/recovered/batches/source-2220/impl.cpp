#include "impl.hpp"

namespace riff {
DestructorImport resource_instance_destructor = 0;
DeleteImport resource_instance_delete = 0;
} // namespace riff

namespace riff {

// Original VA 0x453310, 37 bytes, thiscall slot with a stack flags argument.
// ECX points at the secondary base at full-object +0x14, so the thunk first
// subtracts 0x14, destroys the full object, and, only when bit 0 of the flags
// byte is set, passes that same full-object pointer to operator delete.
// EAX returns the full-object pointer, even when the storage was released.
ResourceInstance* RIFF_THISCALL
ResourceInstanceSecondary::scalar_deleting_destructor(uint32_t flags) {
    ResourceInstance* const self = reinterpret_cast<ResourceInstance*>(
        reinterpret_cast<unsigned char*>(this) - offsetof(ResourceInstance, secondary));

    resource_instance_destructor(self);

    if (flags & 1u)
        resource_instance_delete(self);

    return self;
}

} // namespace riff
