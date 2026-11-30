#include "impl.hpp"
extern "C" void* memset(void*, int, size_t);

ApplicationService* application_service_singleton = 0;

ApplicationService* ApplicationService::construct() {
    application_service_singleton = this;
    vtable_address = 0x009fbdc4u;
    field_14 = 1;
    field_140 = 0;
    field_144 = 0;
    for (unsigned i = 0; i < 4; ++i) fields_04_10[i] = 0;
    for (unsigned i = 0; i < 9; ++i) fields_18_38[i] = 0;
    field_3c = 0xfffffffeu;
    memset(buffer, 0, sizeof(buffer));
    return this;
}
