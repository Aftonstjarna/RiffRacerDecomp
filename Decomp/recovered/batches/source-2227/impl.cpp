#include "impl.hpp"

namespace riff_recovered {

ScalarDelete scalar_delete;

// Original VA 0x4178f0..0x417933.  ECX=this, no stack arguments, void return.
//
// The null-begin early return is significant: when begin == 0 the original does
// not read end or capacity, does not call the deallocator, and leaves all three
// words untouched.  With a nonnull begin it caches end once, calls the pool
// slot release for every eight-byte element before end, then reloads begin and
// passes it to the scalar operator-delete import.  Only after that call does it
// zero begin, end and capacity.  An empty but nonnull vector still reaches the
// deallocator, and stale capacity/end values do not affect element traversal.
void RIFF_RECOVERED_THISCALL ResourcePointerVector::dispose() {
    ResourcePointerRecord* const first = begin;
    if (first == 0) return;

    ResourcePointerRecord* const finish = end;
    for (ResourcePointerRecord* current = first; current != finish; ++current) {
        riff_recovered_pool_slot_release(current);
    }

    // The original reloads [this] here rather than reusing the loop register.
    scalar_delete(begin);

    begin = 0;
    end = 0;
    capacity_end = 0;
}

}  // namespace riff_recovered
