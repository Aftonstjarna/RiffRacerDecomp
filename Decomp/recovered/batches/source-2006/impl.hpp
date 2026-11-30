#ifndef RIFF_VIEWPORT_ADD_CONTENT_HPP
#define RIFF_VIEWPORT_ADD_CONTENT_HPP
#include <stdint.h>
#include <stddef.h>

#if defined(_MSC_VER)
#define RIFF_THISCALL __thiscall
#elif defined(__i386__)
#define RIFF_THISCALL __attribute__((thiscall))
#else
#define RIFF_THISCALL
#endif

// The content pointer begins with a Microsoft virtual-base displacement table:
// its second 32-bit word locates a reference-counted base within the object.
struct ViewContent { const int32_t* virtual_base_offsets; };
struct ReferenceBase;
typedef void (RIFF_THISCALL *ReferenceDestroy)(ReferenceBase*, unsigned);
struct ReferenceBase { ReferenceDestroy* vtable; uint32_t references; };
struct ContentVector { ViewContent** begin; ViewContent** end; ViewContent** capacity_end; };
struct ViewportService;
typedef void (RIFF_THISCALL *ServiceCall)(ViewportService*);
struct ViewportService { ServiceCall* vtable; };

// Dependencies supplied by the engine: allocator/free and the global service.
// Grow failure, overflow and exceptions are intentionally delegated to grow.
extern ViewportService* viewport_service;
void content_vector_grow(ContentVector& vector, unsigned extra);

struct Viewport {
    unsigned char unknown_000[0x180];
    uint32_t flags;
    unsigned char unknown_184[0x2c];
    ContentVector content;
    void add_content(ViewContent* value);
};
#endif
