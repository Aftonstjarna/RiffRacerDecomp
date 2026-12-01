#ifndef RIFF_RESOURCE_NAME_NORMALIZE_HPP
#define RIFF_RESOURCE_NAME_NORMALIZE_HPP
#include <stdint.h>
#include <stddef.h>

#if defined(_MSC_VER)
#define RIFF_FASTCALL __fastcall
#elif defined(__GNUC__) && defined(__i386__)
#define RIFF_FASTCALL __attribute__((fastcall))
#else
#define RIFF_FASTCALL
#endif

// Original 32-bit MSVC narrow string representation. The constructor leaves
// unused inline bytes intact; capacity >= 16 selects the heap pointer.
struct NarrowString {
    union Storage { char small[16]; char* heap; } storage;
    uint32_t length;
    uint32_t capacity;
    char* data() { return capacity < 16 ? storage.small : storage.heap; }
};

// Wrapper allocated at 0x41ac9d. The inner 0x50-byte manager is intentionally
// opaque here; it is constructed by the dependency at 0x417810.
struct ResourceNameManager {
    uint8_t initial_case_flag;
    uint8_t initial_slash_flag;
    uint8_t initial_slash;
    uint8_t padding03;
    unsigned char manager[0x50];
    uint8_t case_flag;
    uint8_t slash_flag;
    uint8_t slash;
    uint8_t padding57;
};
static_assert(offsetof(NarrowString, length) == 0x10, "string length offset");
static_assert(offsetof(NarrowString, capacity) == 0x14, "string capacity offset");
static_assert(sizeof(NarrowString) == 0x18, "string layout");
static_assert(offsetof(ResourceNameManager, case_flag) == 0x54, "flag offset");
static_assert(sizeof(ResourceNameManager) == 0x58, "wrapper layout");

// Port-supplied dependencies. assign_range is the original 0x416520 normal
// assignment contract. allocate is operator new; construct_manager corresponds
// to 0x417810 and is responsible for the embedded manager and its name.
extern "C" NarrowString* resource_narrow_assign_range(NarrowString*, const char*, uint32_t);
extern "C" void* resource_allocate(uint32_t);
extern "C" void resource_construct_manager(void*, const char*);
extern "C" ResourceNameManager* resource_name_manager;

// Original is a register-argument routine: ECX=output and EDX=input, no
// stack arguments, EAX=output. The C++ fastcall declaration models that ABI.
extern "C" NarrowString* RIFF_FASTCALL resource_name_normalize(NarrowString* output, const char* input);
#endif
