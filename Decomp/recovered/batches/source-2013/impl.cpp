#include "impl.hpp"
// Game.exe VA 0x498e00, thiscall. The named services stand for existing engine
// routines 0x498f50, 0x42bfd0 (with allocation), and 0x453580 respectively.
// Identities of the registry, groups, and reference-bearing objects are inferred.
void CleanupWorker::stop_cleanup() {
    worker_stop_services.prepare(this);
    cleaning = 1;
    ResourceRegistry* registry = *worker_stop_services.registry;
    if (!registry) {
        registry = worker_stop_services.create_registry();
        *worker_stop_services.registry = registry;
    }
    for (ResourceGroup** group = registry->begin; group != registry->end; ++group) {
        ResourceGroup* current = *group;
        if (current->retain != 0) continue;
        for (uint32_t i = 0; i < static_cast<uint32_t>(current->end - current->begin); ++i) {
            Resource* resource = current->begin[i];
            if (!resource) continue;
            ResourceReference* reference = resource->reference;
            if (reference) {
                Owner* owner = reinterpret_cast<Owner*>(reinterpret_cast<uint8_t*>(reference) + 4 + reference->virtual_bases->offset);
                --owner->references;
                if (!owner->references) owner->vtable->release(owner, 1);
                resource->reference = 0;
            }
            worker_stop_services.mark_pool_chain(resource);
        }
    }
    cleaning = 0;
}
