// Behavioral recovery of Game.exe VA 0x5b57f0.
// See impl.hpp for the accepted-assembly, caller and layout evidence.
#include "impl.hpp"

namespace rr {
namespace recovered {
namespace zlib {

int ZStream::inflateEnd()
{
    return inflateEndNullable(this);
}

int ZStream::inflateEndNullable(ZStream* stream)
{
    // Original order: this, state, zfree.  The state word is read only after
    // this is known non-null, and is reused for the first free.  The later
    // second free deliberately reloads stream->state, matching the original.
    InflateState* state = stream != 0 ? stream->state : 0;
    if (state != 0 && stream->zfree != 0) {
        // zlib's inflateEnd frees the optional sliding window first.  The
        // window value and callback target are loaded before the call.  A
        // callback may mutate the stream; the second call below then uses the
        // newly stored zfree/opaque/state values, and state is cleared only
        // after that second call.
        if (state->window != 0)
            stream->zfree(stream->opaque, state->window);

        stream->zfree(stream->opaque, stream->state);
        stream->state = 0;
        return 0;
    }
    return -2;
}

} // namespace zlib
} // namespace recovered
} // namespace rr
