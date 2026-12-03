#ifndef RR_RECOVERED_DECODE_WORKER_CREATE_HPP
#define RR_RECOVERED_DECODE_WORKER_CREATE_HPP

// Recovered from Riff Racer Game.exe (SHA-256
// 2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2),
// original VA 0x0055BE40 (RVA 0x15BE40), 95 bytes.
//
// Decode-worker factory.  The original routine is a member-style factory:
// ECX carries the decoder context, the return value is EAX and the epilogue
// is a plain RET.  The caller-pushed dword at [ESP+8] is never read by the
// original body.  The object requested from malloc is 0x6FC8 bytes and the
// only field this routine itself writes is the creation flag at +0x6EDC.

#include <stddef.h>
#include <stdint.h>

#ifdef _MSC_VER
#define RR_THISCALL __thiscall
#define RR_FASTCALL __fastcall
#else
#define RR_THISCALL __attribute__((thiscall))
#define RR_FASTCALL __attribute__((fastcall))
#endif

namespace rr {
namespace recovered {

// Size passed to the original malloc import (0x0092D39C).
static const size_t kDecodeWorkerObjectBytes = 0x6FC8u;

// Dword set to 1 after successful construction/initialization.
static const size_t kDecodeWorkerCreatedOffset = 0x6EDCu;

struct DecodeWorkerContext;

// The original 0x6FC8-byte object.  Its real field names remain unresolved;
// the byte storage preserves the exact observed size and offsets.  The three
// helper entry points are original dependencies that were not part of this
// bounded recovery and are declared with their observed ABI:
//   0x00589EC0  ECX=object, EDX=context, plain RET
//   0x0058EA20  ECX=object, returns EAX==1 for success
//   0x0058A800  ECX=object, plain RET
struct DecodeWorker {
    unsigned char storage[kDecodeWorkerObjectBytes];

    // Factory entry point.  The original passes the decoder context in ECX
    // and receives the result in EAX; a fastcall static method reproduces that
    // register convention without inventing a dereferenced `this` object.
    static DecodeWorker* RR_FASTCALL create(DecodeWorkerContext* context);

    void RR_FASTCALL construct(DecodeWorkerContext* context);
    int RR_THISCALL initialize();
    void RR_THISCALL destroy();
};

// The owner/parameter object supplied in ECX to the original factory.  The
// factory forwards it, still in EDX, to DecodeWorker::construct.  Its concrete
// layout is outside this 95-byte routine's recovery scope.
struct DecodeWorkerContext {
};

} // namespace recovered
} // namespace rr

// Engine-wide readiness flag read at original VA 0x00BFCD24.  The original
// lazy initialization path sets it to 1 after preparing decoder subsystems;
// the factory refuses to run while it is zero.
extern "C" uint32_t g_decode_worker_ready;

#endif // RR_RECOVERED_DECODE_WORKER_CREATE_HPP
