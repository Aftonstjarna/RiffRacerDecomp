#ifndef RECORD20_REALLOCATE_HPP
#define RECORD20_REALLOCATE_HPP
#include <stdint.h>

// These hooks represent the original imported operator new, operator delete,
// and std::_Xbad_alloc. The last normally throws and does not return.
// The embedding application supplies these hooks with the matching allocator.
extern "C" void* record20_allocate(uint32_t bytes);
extern "C" void record20_deallocate(void* address);
extern "C" void record20_bad_alloc();

// VA 0x52c750, x86 thiscall. The three fields are begin, end and
// allocation end. The record contents and enclosing owner are unidentified.
// End must be reachable from begin in 20-byte steps, and the caller must
// provide sufficient destination storage; the original performs no size check.
struct Record20Array {
    unsigned char* begin;
    unsigned char* end;
    unsigned char* capacity_end;
    void reallocate(uint32_t capacity);
};
#endif
