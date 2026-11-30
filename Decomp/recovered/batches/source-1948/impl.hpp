#ifndef RECOVERED_RECORD12_VECTOR_HPP
#define RECOVERED_RECORD12_VECTOR_HPP
#include <stdint.h>

struct Record12 { uint32_t word[3]; };
struct Record12Vector {
    Record12* begin;
    Record12* end;
    Record12* capacity_end;
    // The caller supplies an unused pointer; x86 thiscall callee pops it.
    void ensure_spare(Record12* unused);
    // External integration points: 0x429b50 and the throwing import 0x92d168.
    void reallocate(uint32_t capacity);
};
extern void record12_length_error();
#endif
