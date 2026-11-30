#include "impl.hpp"

int32_t ResourceKeyName::insert_animation_key() {
    PoolDescriptor temporary = {0, 0};
    if (!resource_name_arena) {
        resource_name_arena = static_cast<unsigned char*>(resource_name_allocate(0x20000));
        resource_name_zero(resource_name_arena, 0x20000);
        *reinterpret_cast<uint32_t*>(resource_name_arena) = 0x80000001u;
        *reinterpret_cast<uint32_t*>(resource_name_arena + 8) = 0x4000bfffu;
    }
    resource_name_make(&temporary, reinterpret_cast<const char*>(this));
    ResourceManager* manager = resource_name_manager();
    int32_t result = resource_name_manager_insert(manager, &temporary);
    resource_name_release(&temporary);
    return result;
}
