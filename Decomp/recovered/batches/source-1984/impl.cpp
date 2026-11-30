#include "impl.hpp"

// Game.exe 0x41da10, thiscall, one unsigned capacity argument. The caller
// at 0x43f5b6 uses this as a reserve operation. A valid call has sufficient
// requested capacity for the existing records; the routine does not check it.
void WorkerRecord12Vector::reallocate(uint32_t capacity) {
    WorkerRecord12* replacement = 0;
    if (capacity != 0) {
        if (capacity <= 0x15555555u)
            replacement = static_cast<WorkerRecord12*>(worker_record12_allocate(capacity * 12u));
        if (!replacement)
            worker_record12_allocation_failure();
    }
    // The original's SEH cleanup deletes replacement if copying throws.
    // GCC's freestanding behavioral harness disables exceptions; Windows builds
    // can express the same cleanup through the C++ exception machinery.
#if defined(_MSC_VER) || defined(__EXCEPTIONS)
    try {
        worker_record12_copy_construct(begin, end, replacement, capacity);
    } catch (...) {
        worker_record12_deallocate(replacement);
        throw;
    }
#else
    worker_record12_copy_construct(begin, end, replacement, capacity);
#endif
    // The PE32 code subtracts addresses in 32 bits and divides as signed bytes.
    uint32_t byte_difference = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(end)) -
                               static_cast<uint32_t>(reinterpret_cast<uintptr_t>(begin));
    int32_t signed_difference = byte_difference <= 0x7fffffffu
        ? static_cast<int32_t>(byte_difference)
        : -1 - static_cast<int32_t>(0xffffffffu - byte_difference);
    int32_t count = signed_difference / 12;
    if (begin) {
        worker_record12_destroy_range(begin, end, count);
        worker_record12_deallocate(begin);
    }
    begin = replacement;
    // Integer arithmetic also models the original's null + zero and wrapping
    // pointer arithmetic on i386; addresses above 32 bits are outside its ABI.
    uintptr_t base = reinterpret_cast<uintptr_t>(replacement);
    capacity_end = reinterpret_cast<WorkerRecord12*>(base + static_cast<uintptr_t>(capacity * 12u));
    end = reinterpret_cast<WorkerRecord12*>(base + static_cast<uint32_t>(count) * 12u);
}
