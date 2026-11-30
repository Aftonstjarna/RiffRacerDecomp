#ifndef RIFF_WORKER_COLLECT_HPP
#define RIFF_WORKER_COLLECT_HPP
#include <stdint.h>

#if defined(_MSC_VER)
#define RIFF_STDCALL __stdcall
#elif defined(__i386__)
#define RIFF_STDCALL __attribute__((stdcall))
#else
#define RIFF_STDCALL
#endif

struct WorkerRecord;
struct WorkerPointerVector {
    WorkerRecord** begin;
    WorkerRecord** end;
    WorkerRecord** capacity;
};
struct WorkerSlot {
    WorkerPointerVector records;
    uint8_t other_fields[0x1a0];
};
struct WorkerCollectOwner {
    uint8_t unknown_000[0x460];
    uint32_t handles[2];
    uint8_t unknown_468[0x68];
    uint32_t results[2];
    uint8_t unknown_4d8[0x6c8];
    uint8_t skip_wait;
};
struct WorkerCollectContext {
    uint8_t unknown_000[0x2938];
    WorkerPointerVector recycled;
    WorkerSlot slots[2];
    uint8_t unknown_2c9c[0x30];
    WorkerSlot* selected;
    uint32_t slot_index;
    uint32_t collect_slot();
};

// These are engine integration points, intentionally not reconstructed here.
typedef uint32_t (RIFF_STDCALL *WorkerWait)(uint32_t handle, uint32_t milliseconds);
struct WorkerCollectServices {
    WorkerCollectOwner* owner;
    WorkerWait wait;
    void (*reset_record)(WorkerRecord*);
    void (*ensure_spare)(WorkerPointerVector*);
    void (*reset_slot)(WorkerSlot*);
};
extern WorkerCollectServices worker_collect_services;
#endif
