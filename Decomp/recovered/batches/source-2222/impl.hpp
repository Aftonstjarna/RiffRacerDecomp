#ifndef RIFF_ARCHIVE_MEMBER_COPY_RANGE_48A350_HPP
#define RIFF_ARCHIVE_MEMBER_COPY_RANGE_48A350_HPP

#include <stdint.h>

// One element of the shared 8-byte copy loop at Game.exe VA 0x48a350.
// The element's meaning is unresolved: the routine only copies two adjacent
// 32-bit words, and both recovered callers use std::vector-like
// begin/end/capacity triples at +0/+4/+8 over eight-byte records.
struct WordPair8 {
    uint32_t low;
    uint32_t high;
};

static_assert(sizeof(WordPair8) == 8, "8-byte element layout");

// Copies the half-open element range [first, last) to destination and returns
// the advanced destination. The original receives first in ECX, last in EDX and
// destination as a caller-cleaned stack argument and leaves the advanced
// destination in EAX; this portable signature documents that convention rather
// than reproducing it (no recovered caller consumes the result). A null
// destination suppresses the memory access for the current element only.
WordPair8* archive_member_copy_range_48a350(const WordPair8* first,
                                            const WordPair8* last,
                                            WordPair8* destination);

#endif
