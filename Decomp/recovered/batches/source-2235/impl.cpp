#include "impl.hpp"

#include <stddef.h>

static_assert(sizeof(rr::recovered::DecodeWorker) ==
                  rr::recovered::kDecodeWorkerObjectBytes,
              "original decoder object size");
static_assert(rr::recovered::kDecodeWorkerCreatedOffset + 4 <=
                  rr::recovered::kDecodeWorkerObjectBytes,
              "creation flag must live inside the decoder object");

// Original imports: malloc at IAT VA 0x0092D39C, free at 0x0092D3A4.
// They are the CRT allocator pair, not operator new/delete.  The original
// calls them through the PE import table, so the MSVC build uses dllimport;
// the freestanding Linux test supplies its own controlled CRT replacements.
#ifdef _MSC_VER
extern "C" __declspec(dllimport) void* malloc(size_t bytes);
extern "C" __declspec(dllimport) void free(void* block);
#else
extern "C" void* malloc(size_t bytes);
extern "C" void free(void* block);
#endif

namespace rr {
namespace recovered {

DecodeWorker* RR_FASTCALL DecodeWorker::create(DecodeWorkerContext* context) {
    // 0x0055BE40: cmp dword ptr [0x00BFCD24], 0 / je return_null.
    // Any nonzero value passes; comparison is against zero, not against 1.
    if (g_decode_worker_ready == 0)
        return 0;

    // 0x0055BE4D: push 0x6FC8 / call [0x0092D39C].
    DecodeWorker* worker = static_cast<DecodeWorker*>(malloc(kDecodeWorkerObjectBytes));
    if (worker == 0)
        return 0;

    // 0x0055BE61: EDX=context (ECX of the factory), ECX=worker.
    worker->construct(context);

    // 0x0055BE6C: call initialize / cmp eax,1 / je success.
    if (worker->initialize() == 1) {
        // 0x0055BE8C: mov dword ptr [esi+0x6EDC], 1 / mov eax,esi.
        *reinterpret_cast<uint32_t*>(worker->storage +
                                     kDecodeWorkerCreatedOffset) = 1;
        return worker;
    }

    // 0x0055BE76: failed initialization destroys the partial object and
    // releases the allocation, then returns null.
    worker->destroy();
    free(worker);
    return 0;
}

} // namespace recovered
} // namespace rr
