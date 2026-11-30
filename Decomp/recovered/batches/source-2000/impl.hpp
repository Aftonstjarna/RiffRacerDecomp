#ifndef RIFF_WORKER_EMBEDDED_HPP
#define RIFF_WORKER_EMBEDDED_HPP
#include <stdint.h>
#ifdef _MSC_VER
#define RIFF_THISCALL __thiscall
#else
#define RIFF_THISCALL __attribute__((thiscall))
#endif
namespace riff {
// Original i386 layouts. Addresses are represented as 32-bit values.
struct PointerVector {
    uint32_t begin, end, capacity_end;
    // Integration point, Game.exe 0x42c2a0 (including allocation/growth).
    void RIFF_THISCALL append(const uint32_t* value);
};
struct WorkerManager {
    uint32_t unknown_00;
    PointerVector workers;
};
struct WorkerEmbedded {
    uint32_t vtable;             // +00, original address 0x9fb588
    float transform[12];         // +04, 3x3 identity followed by zeros
    uint32_t unknown_34[7];      // +34
    float unknown_50;            // +50, 10.0f
    uint32_t unknown_54[3];      // +54
    uint16_t flags_60;           // +60, 1; bytes +62..+63 untouched
    uint16_t untouched_62;
    uint32_t unknown_64[3];      // +64
    WorkerEmbedded* RIFF_THISCALL construct();
};
// Port integration supplies the manager corresponding to global 0xc0d424.
WorkerManager* worker_manager();
}
#endif
