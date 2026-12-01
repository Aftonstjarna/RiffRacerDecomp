#include "impl.hpp"

// Original Game.exe VA 0x41abf0..0x41ad3b, SHA-256
// 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2.
// Like the original, this constructs into fresh storage and does not destroy a
// pre-existing string. Input must be readable and NUL terminated. The global
// manager is checked inside the loop, not for an empty input.
extern "C" NarrowString* RIFF_FASTCALL
resource_name_normalize(NarrowString* output, const char* input) {
    output->capacity = 15;
    output->length = 0;
    output->storage.small[0] = 0;
    uint32_t length = 0;
    while (input[length] != 0) ++length;
    resource_narrow_assign_range(output, input, length);
    const uint32_t count = output->length;
    for (uint32_t i = 0; i < count; ++i) {
        unsigned char ch = static_cast<unsigned char>(output->data()[i]);
        ResourceNameManager* manager = resource_name_manager;
        if (!manager) {
            manager = static_cast<ResourceNameManager*>(resource_allocate(0x58));
            if (manager) {
                manager->initial_case_flag = 0;
                manager->initial_slash_flag = 1;
                manager->initial_slash = '\\';
                resource_construct_manager(manager->manager, "elAnimationResource");
                manager->case_flag = 0;
                manager->slash_flag = 1;
                manager->slash = '\\';
            }
            resource_name_manager = manager;
        }
        // The original dereferences a null allocation result; the allocator's
        // normal contract is to return storage or throw, not return null.
        if (manager->case_flag == 0 && ch >= 'A' && ch <= 'Z')
            ch = static_cast<unsigned char>(ch + ('a' - 'A'));
        if (manager->slash_flag != 0 && ch == '\\') ch = manager->slash;
        output->data()[i] = static_cast<char>(ch);
    }
    return output;
}
