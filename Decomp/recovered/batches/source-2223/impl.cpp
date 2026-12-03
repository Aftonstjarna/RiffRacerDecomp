#include "impl.hpp"

namespace riff {

DeleteImport worker_view_delete = 0;

// Original VA 0x43ed80, 51 bytes, thiscall, no arguments and no return value.
//
// The original returns immediately when begin is null, without looking at end
// or capacity.  Otherwise it passes the current begin and end to the accepted
// range-destroy helper, reloads begin from the object after that call (the
// helper or one of its callbacks may have changed it), passes that reloaded
// pointer to scalar operator delete, and then clears all three vector words.
// Capacity is never an input to the range walk; it is only cleared afterwards.
void RIFF_THISCALL WorkerReferenceVectorStorage::release() {
    if (begin) {
        worker_view_pointer_range_destroy(begin, end);
        worker_view_delete(begin);
        begin = 0;
        end = 0;
        capacity = 0;
    }
}

} // namespace riff
