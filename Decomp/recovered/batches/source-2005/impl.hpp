#ifndef RIFF_PREPARE_CLEANUP_HPP
#define RIFF_PREPARE_CLEANUP_HPP
#include <stdint.h>
#if defined(_MSC_VER)
#define RIFF_STDCALL __stdcall
#define RIFF_THISCALL __thiscall
#elif defined(__i386__)
#define RIFF_STDCALL __attribute__((stdcall))
#define RIFF_THISCALL __attribute__((thiscall))
#else
#define RIFF_STDCALL
#define RIFF_THISCALL
#endif
struct CleanupWorker;
struct CleanupOwner;
struct CleanupOwnerVtable { void (RIFF_THISCALL *release)(CleanupOwner*, int); };
struct CleanupOwner { CleanupOwnerVtable* vtable; uint32_t references; };
struct CleanupObjectVtable { uint32_t unknown; int32_t owner_offset; };
struct CleanupObject { CleanupObjectVtable* vtable; };
struct CleanupRecord { CleanupObject* object; uint32_t payload[5]; };
struct CleanupMarked { uint8_t unknown[0x2b]; uint8_t mark; };
struct CleanupList { CleanupMarked** begin; CleanupMarked** end; };
struct CleanupWorker {
    uint8_t unknown00[0x30];
    uint32_t cursor30, cursor34;
    uint8_t unknown38[0x28];
    CleanupRecord* records_begin;
    CleanupRecord* records_end;
    uint8_t unknown68[0x10];
    uint32_t cursor78, cursor7c, unknown80, cursor84, cursor88;
    uint8_t unknown8c[0x34];
    void* event_c0;
    void* event_c4;
    void* event_c8;
    uint32_t saved_cc;
    uint8_t unknownd0, active;
    uint8_t unknownd2[0x29d5 - 0xd2];
    uint8_t mark_slot0;
    uint8_t unknown29d6[0x2b81 - 0x29d6];
    uint8_t mark_slot1;
    void prepare_cleanup();
};
typedef uint32_t (RIFF_STDCALL *CleanupWait)(void*, uint32_t);
typedef int (RIFF_STDCALL *CleanupEvent)(void*);
struct CleanupServices {
    CleanupWait wait;
    CleanupEvent set_event;
    CleanupEvent reset_event;
    void (*collect)(CleanupWorker*);
    void (*flush)(CleanupWorker*, uint8_t);
    CleanupList** list;
};
extern CleanupServices cleanup_services;
#endif
