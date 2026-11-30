#ifndef WORKER_STOP_CLEANUP_HPP
#define WORKER_STOP_CLEANUP_HPP
#include <stdint.h>
#if defined(_MSC_VER)
#define RIFF_THISCALL __thiscall
#elif defined(__i386__)
#define RIFF_THISCALL __attribute__((thiscall))
#else
#define RIFF_THISCALL
#endif
struct CleanupWorker;
struct Resource;
struct Owner;
struct OwnerVtable { void (RIFF_THISCALL *release)(Owner*, int); };
struct Owner { OwnerVtable* vtable; uint32_t references; };
struct VirtualBaseTable { int32_t unused; int32_t offset; };
struct ResourceReference { uint32_t unknown; VirtualBaseTable* virtual_bases; };
struct Resource { uint8_t unknown[0x10]; ResourceReference* reference; };
struct ResourceGroup { uint8_t unknown[0x1b0]; Resource** begin; Resource** end; uint8_t unknown1b8[8]; uint32_t retain; };
struct ResourceRegistry { ResourceGroup** begin; ResourceGroup** end; ResourceGroup** capacity; };
struct CleanupWorker { uint8_t unknown[0x2d10]; uint8_t cleaning; void stop_cleanup(); };
struct WorkerStopServices {
    void (*prepare)(CleanupWorker*);
    ResourceRegistry** registry;
    ResourceRegistry* (*create_registry)();
    void (*mark_pool_chain)(Resource*);
};
extern WorkerStopServices worker_stop_services;
#endif
