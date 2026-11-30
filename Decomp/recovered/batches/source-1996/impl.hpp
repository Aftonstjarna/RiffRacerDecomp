#ifndef WORKER_FLUSH_SLOT_HPP
#define WORKER_FLUSH_SLOT_HPP
#include <stdint.h>
#if defined(_MSC_VER)
#define WORKER_THISCALL __thiscall
#define WORKER_STDCALL __stdcall
#elif defined(__i386__)
#define WORKER_THISCALL __attribute__((thiscall))
#define WORKER_STDCALL __attribute__((stdcall))
#else
#define WORKER_THISCALL
#define WORKER_STDCALL
#endif
struct WorkerOwner;
typedef void (WORKER_THISCALL *WorkerRelease)(WorkerOwner*, int);
struct WorkerOwnerTable { WorkerRelease release; };
struct WorkerOwner { WorkerOwnerTable* table; uint32_t references; };
struct WorkerObjectTable { uint32_t unknown; int32_t owner_offset; };
struct WorkerObject { WorkerObjectTable* table; };
struct WorkerRecord { WorkerObject* object; uint32_t payload[5]; };
struct WorkerRange { WorkerRecord* begin; WorkerRecord* end; };
struct WorkerSlot { uint8_t unknown[0x91]; uint8_t flush, flag1, flag2; };
struct WorkerEvents {
    uint8_t unknown[0x458];
    void* set_event[2];
    void* reset_event[2];
    WorkerSlot* published[2];
};
struct WorkerClock;
typedef void (WORKER_THISCALL *WorkerClockCallback)(WorkerClock*);
struct WorkerClockTable { void* unknown[17]; WorkerClockCallback advance; };
struct WorkerClock { WorkerClockTable* table; uint8_t unknown[0x244]; uint32_t index; };
typedef int (WORKER_STDCALL *WorkerEventFunction)(void*);
// The globals and imports are supplied by the embedding engine or test adapter.
extern WorkerEvents* worker_events;
extern WorkerClock* worker_clock;
extern WorkerEventFunction worker_reset_event;
extern WorkerEventFunction worker_set_event;
struct Worker {
    uint8_t unknown0[0x28];
    uint32_t flush_count;
    uint8_t unknown2c[4];
    uint32_t cursor30, cursor34;
    uint8_t unknown38[0x28];
    WorkerRange records;
    uint8_t unknown68[0x10];
    uint32_t cursor78, cursor7c, unknown80, cursor84, cursor88;
    uint8_t unknown8c[0x2ccc - 0x8c];
    WorkerSlot* current;
    uint32_t event_index, clock_index, record_index;
    uint8_t unknown2cdc[0x35];
    uint8_t flag1, flag2;
    void flush_slot(uint8_t flag);
};
#endif
