#include "impl.hpp"

// Game.exe 0x51a450, ECX=this, one stack argument, callee cleanup.
// Its callers at 0x59c929/0x59c943 reserve 0x10000 bytes and the caller
// at 0x5c1dbf requests one more byte than its current logical size.
void WorkerByteVector::reallocate(uint32_t capacity) {
    uint8_t* replacement = 0;
    if (capacity != 0) {
        replacement = static_cast<uint8_t*>(worker_byte_allocate(capacity));
        if (!replacement)
            worker_byte_allocation_failure();
    }

    // The original calls memmove even for zero bytes, then reloads the
    // original fields before computing the size and releasing the old block.
    size_t copy_size = reinterpret_cast<uintptr_t>(end) - reinterpret_cast<uintptr_t>(begin);
    worker_byte_move(replacement, begin, copy_size);
    uint8_t* old = begin;
    size_t size = reinterpret_cast<uintptr_t>(end) - reinterpret_cast<uintptr_t>(old);
    if (old)
        worker_byte_deallocate(old);

    begin = replacement;
    capacity_end = reinterpret_cast<uint8_t*>(reinterpret_cast<uintptr_t>(replacement) + capacity);
    end = reinterpret_cast<uint8_t*>(reinterpret_cast<uintptr_t>(replacement) + size);
}
