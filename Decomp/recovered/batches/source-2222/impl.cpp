#include "impl.hpp"

// Game.exe VA 0x48a350..0x48a37b (RVA 0x8a350, 43 bytes). A single return with
// no stack cleanup; the caller removes the destination argument. Callers found
// by scanning .text for direct calls: 0x48a2a2 (archive member clone, which
// allocates capacity*8 bytes and then copies its old range) and 0x49ad89 (an
// unrelated reserve that allocates 0x100 bytes for the same 8-byte records).
// Both call sites also leave unused stack slots below the destination, which
// this routine never reads.
//
// Iteration: test the destination, copy two 32-bit words as one load/store pair
// each in ascending order, advance source and destination by eight bytes, and
// stop only when source equals the end. The destination advances even when it
// was null, so only the first element of a null-destination call is skipped; a
// second element would tentatively write address 8. The end must be reachable
// from the start by eight-byte increments or the loop never terminates.
WordPair8* archive_member_copy_range_48a350(const WordPair8* first,
                                            const WordPair8* last,
                                            WordPair8* destination) {
    uintptr_t source = reinterpret_cast<uintptr_t>(first);
    const uintptr_t end = reinterpret_cast<uintptr_t>(last);
    uintptr_t out = reinterpret_cast<uintptr_t>(destination);
    while (source != end) {
        if (out != 0) {
            // Volatile keeps the original's interleaved 32-bit load/store
            // order, which is observable when the ranges partially overlap
            // (for example destination == source + 4).
            volatile uint32_t* dst_words =
                reinterpret_cast<volatile uint32_t*>(out);
            const volatile uint32_t* src_words =
                reinterpret_cast<const volatile uint32_t*>(source);
            dst_words[0] = src_words[0];
            dst_words[1] = src_words[1];
        }
        source += 8;
        out += 8;
    }
    return reinterpret_cast<WordPair8*>(out);
}
