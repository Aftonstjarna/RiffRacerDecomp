#ifndef RIFF_APPLICATION_SERVICE_HPP
#define RIFF_APPLICATION_SERVICE_HPP
#include <stddef.h>
#include <stdint.h>

// Known 32-bit Windows object layout at 0x48ce90. Field meanings and the
// vtable's contents have not been established by this constructor alone.
struct ApplicationService {
    uint32_t vtable_address;
    uint32_t fields_04_10[4];
    uint32_t field_14;
    uint32_t fields_18_38[9];
    uint32_t field_3c;
    uint8_t buffer[0x100];
    uint8_t field_140;
    uint8_t untouched_141_143[3];
    uint32_t field_144;

    ApplicationService* construct();
};
static_assert(offsetof(ApplicationService, buffer) == 0x40, "buffer offset");
static_assert(offsetof(ApplicationService, field_140) == 0x140, "byte offset");
static_assert(offsetof(ApplicationService, field_144) == 0x144, "last word offset");
static_assert(sizeof(ApplicationService) == 0x148, "object extent");

// Integration binds this to the application service singleton. This pointer is
// deliberately separate from the 32-bit object representation on 64-bit hosts.
extern ApplicationService* application_service_singleton;
#endif
