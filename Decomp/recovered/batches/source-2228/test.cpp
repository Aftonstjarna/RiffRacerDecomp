// GCC/Linux behavioral harness for the recovered VA 0x5b57f0 routine.
// This file is test-only and is not part of the native MSVC implementation
// build.  It compares every scenario against the accepted original assembly
// linked at the original VA, not against expected bytes from the recovered
// implementation alone.
#include "impl.hpp"

extern "C" int __attribute__((thiscall))
original_vfs_callback_release_5b57f0(void* self);

extern "C" void test_write(const char* data, unsigned size);

namespace {

using rr::recovered::zlib::InflateState;
using rr::recovered::zlib::ZStream;
using rr::recovered::zlib::AllocFunc;

struct Call {
    void* opaque;
    void* address;
    int which;
};

enum Kind {
    K_NORMAL,
    K_NULL_STREAM,
    K_NULL_STATE,
    K_NULL_ZFREE
};

enum Mutation {
    M_NONE,
    M_STATE_OPAQUE,
    M_ZFREE,
    M_STATE_NULL,
    M_WINDOW,
    M_ALL
};

struct Case {
    const char* name;
    Kind kind;
    bool has_window;
    Mutation mutation;
};

struct StreamFixture {
    ZStream stream;
    unsigned char guard[16];
};

struct StateFixture {
    InflateState state;
    unsigned char guard[16];
};

struct Snapshot {
    int result;
    StreamFixture before_stream;
    StateFixture before_state1;
    StateFixture before_state2;
    StreamFixture after_stream;
    StateFixture after_state1;
    StateFixture after_state2;
    Call calls[8];
    unsigned call_count;
};

static const unsigned OPAQUE0 = 0x21222324u;
static const unsigned OPAQUE1 = 0x33333333u;
static const unsigned WINDOW0 = 0x31323334u;
static const unsigned WINDOW_MUT = 0x44444444u;

static StreamFixture g_stream_fixture;
static StateFixture g_state_fixture;
static StateFixture g_state2_fixture;

static Call g_calls[8];
static unsigned g_call_count;
static ZStream* g_active_stream;
static InflateState* g_primary_state;
static InflateState* g_replacement_state;
static Mutation g_mutation;

static void fill_bytes(void* destination, unsigned char value, unsigned size)
{
    unsigned char* out = static_cast<unsigned char*>(destination);
    for (unsigned i = 0; i < size; ++i)
        out[i] = value;
}

static void copy_bytes(void* destination, const void* source, unsigned size)
{
    unsigned char* out = static_cast<unsigned char*>(destination);
    const unsigned char* in = static_cast<const unsigned char*>(source);
    for (unsigned i = 0; i < size; ++i)
        out[i] = in[i];
}

static bool same_bytes(const void* left, const void* right, unsigned size)
{
    const unsigned char* a = static_cast<const unsigned char*>(left);
    const unsigned char* b = static_cast<const unsigned char*>(right);
    for (unsigned i = 0; i < size; ++i) {
        if (a[i] != b[i])
            return false;
    }
    return true;
}

static bool guard_is(const unsigned char* guard, unsigned size, unsigned char value)
{
    for (unsigned i = 0; i < size; ++i) {
        if (guard[i] != value)
            return false;
    }
    return true;
}

static void record_call(void* opaque, void* address, int which)
{
    const unsigned index = g_call_count;
    if (index < 8) {
        g_calls[index].opaque = opaque;
        g_calls[index].address = address;
        g_calls[index].which = which;
    }
    ++g_call_count;
}

// The first callback is deliberately allowed to mutate the stream.  This is
// the central edge case: the original reloads zfree, opaque and state after the
// window free, and clears state only after the second call.
extern "C" void RR_RECOVERED_CDECL test_free_primary(void* opaque, void* address);

extern "C" void RR_RECOVERED_CDECL test_free_replacement(void* opaque, void* address)
{
    record_call(opaque, address, 2);
}

extern "C" void RR_RECOVERED_CDECL test_free_primary(void* opaque, void* address)
{
    const unsigned index = g_call_count;
    record_call(opaque, address, 1);
    if (index != 0)
        return;

    switch (g_mutation) {
    case M_STATE_OPAQUE:
        g_active_stream->state = g_replacement_state;
        g_active_stream->opaque = reinterpret_cast<void*>(OPAQUE1);
        break;
    case M_ZFREE:
        g_active_stream->zfree = test_free_replacement;
        break;
    case M_STATE_NULL:
        g_active_stream->state = 0;
        break;
    case M_WINDOW:
        g_primary_state->window = reinterpret_cast<void*>(WINDOW_MUT);
        break;
    case M_ALL:
        g_primary_state->window = reinterpret_cast<void*>(WINDOW_MUT);
        g_active_stream->state = g_replacement_state;
        g_active_stream->opaque = reinterpret_cast<void*>(OPAQUE1);
        g_active_stream->zfree = test_free_replacement;
        break;
    default:
        break;
    }
}

static void* RR_RECOVERED_CDECL test_alloc_never(void*, unsigned, unsigned)
{
    return 0;
}

static const Case g_cases[] = {
    {"normal-window", K_NORMAL, true, M_NONE},
    {"normal-no-window", K_NORMAL, false, M_NONE},
    {"null-stream", K_NULL_STREAM, true, M_NONE},
    {"null-state", K_NULL_STATE, true, M_NONE},
    {"null-zfree", K_NULL_ZFREE, true, M_NONE},
    {"null-zfree-no-window", K_NULL_ZFREE, false, M_NONE},
    {"mutate-state-opaque", K_NORMAL, true, M_STATE_OPAQUE},
    {"mutate-zfree", K_NORMAL, true, M_ZFREE},
    {"mutate-state-null", K_NORMAL, true, M_STATE_NULL},
    {"mutate-window", K_NORMAL, true, M_WINDOW},
    {"mutate-all", K_NORMAL, true, M_ALL},
    {"no-window-mutate-state-opaque", K_NORMAL, false, M_STATE_OPAQUE},
    {"no-window-mutate-all", K_NORMAL, false, M_ALL}
};

static void prepare(const Case& item)
{
    g_call_count = 0;
    g_mutation = item.mutation;
    for (unsigned i = 0; i < 8; ++i) {
        g_calls[i].opaque = 0;
        g_calls[i].address = 0;
        g_calls[i].which = 0;
    }

    fill_bytes(&g_stream_fixture, 0xa5, sizeof(g_stream_fixture));
    fill_bytes(&g_state_fixture, 0x5a, sizeof(g_state_fixture));
    fill_bytes(&g_state2_fixture, 0x3c, sizeof(g_state2_fixture));

    ZStream& stream = g_stream_fixture.stream;
    stream.next_in = reinterpret_cast<uint8_t*>(0x01020304u);
    stream.avail_in = 0x11121314u;
    stream.total_in = 0x15161718u;
    stream.next_out = reinterpret_cast<uint8_t*>(0x191a1b1cu);
    stream.avail_out = 0x1d1e1f20u;
    stream.total_out = 0x21222324u;
    stream.msg = reinterpret_cast<char*>(0x25262728u);
    stream.state = item.kind == K_NULL_STATE ? 0 : &g_state_fixture.state;
    stream.zalloc = test_alloc_never;
    stream.zfree = item.kind == K_NULL_ZFREE ? 0 : test_free_primary;
    stream.opaque = reinterpret_cast<void*>(OPAQUE0);

    g_state_fixture.state.window = item.has_window ? reinterpret_cast<void*>(WINDOW0) : 0;
    g_state2_fixture.state.window = reinterpret_cast<void*>(0x41424344u);

    g_active_stream = &stream;
    g_primary_state = &g_state_fixture.state;
    g_replacement_state = &g_state2_fixture.state;
}

static void run_case(bool use_original, const Case& item, Snapshot& out)
{
    prepare(item);

    copy_bytes(&out.before_stream, &g_stream_fixture, sizeof(g_stream_fixture));
    copy_bytes(&out.before_state1, &g_state_fixture, sizeof(g_state_fixture));
    copy_bytes(&out.before_state2, &g_state2_fixture, sizeof(g_state2_fixture));

    int result;
    if (item.kind == K_NULL_STREAM) {
        if (use_original)
            result = original_vfs_callback_release_5b57f0(0);
        else
            result = ZStream::inflateEndNullable(0);
    } else {
        if (use_original)
            result = original_vfs_callback_release_5b57f0(&g_stream_fixture.stream);
        else
            result = g_stream_fixture.stream.inflateEnd();
    }

    out.result = result;
    copy_bytes(&out.after_stream, &g_stream_fixture, sizeof(g_stream_fixture));
    copy_bytes(&out.after_state1, &g_state_fixture, sizeof(g_state_fixture));
    copy_bytes(&out.after_state2, &g_state2_fixture, sizeof(g_state2_fixture));
    out.call_count = g_call_count;
    for (unsigned i = 0; i < 8; ++i)
        out.calls[i] = g_calls[i];
}

static bool same_snapshot(const Snapshot& left, const Snapshot& right)
{
    if (left.result != right.result || left.call_count != right.call_count)
        return false;
    if (!same_bytes(&left.before_stream, &right.before_stream, sizeof(StreamFixture)))
        return false;
    if (!same_bytes(&left.before_state1, &right.before_state1, sizeof(StateFixture)))
        return false;
    if (!same_bytes(&left.before_state2, &right.before_state2, sizeof(StateFixture)))
        return false;
    if (!same_bytes(&left.after_stream, &right.after_stream, sizeof(StreamFixture)))
        return false;
    if (!same_bytes(&left.after_state1, &right.after_state1, sizeof(StateFixture)))
        return false;
    if (!same_bytes(&left.after_state2, &right.after_state2, sizeof(StateFixture)))
        return false;
    for (unsigned i = 0; i < 8; ++i) {
        if (left.calls[i].opaque != right.calls[i].opaque ||
            left.calls[i].address != right.calls[i].address ||
            left.calls[i].which != right.calls[i].which)
            return false;
    }
    return true;
}

static bool same_stream_prefix(const ZStream& before, const ZStream& after)
{
    return before.next_in == after.next_in &&
           before.avail_in == after.avail_in &&
           before.total_in == after.total_in &&
           before.next_out == after.next_out &&
           before.avail_out == after.avail_out &&
           before.total_out == after.total_out &&
           before.msg == after.msg &&
           before.zalloc == after.zalloc;
}

static bool same_state_prefix(const InflateState& before, const InflateState& after)
{
    for (unsigned i = 0; i < 0x34; ++i) {
        if (before.reserved_00[i] != after.reserved_00[i])
            return false;
    }
    return true;
}

static bool call_is(const Call& call, int which, unsigned opaque, void* address)
{
    return call.which == which &&
           call.opaque == reinterpret_cast<void*>(opaque) &&
           call.address == address;
}

static bool check_failure(const Snapshot& snapshot)
{
    if (snapshot.result != -2 || snapshot.call_count != 0)
        return false;
    if (!same_bytes(&snapshot.before_stream, &snapshot.after_stream, sizeof(StreamFixture)))
        return false;
    if (!same_bytes(&snapshot.before_state1, &snapshot.after_state1, sizeof(StateFixture)))
        return false;
    if (!same_bytes(&snapshot.before_state2, &snapshot.after_state2, sizeof(StateFixture)))
        return false;
    return true;
}

static bool check_success(const Case& item, const Snapshot& snapshot)
{
    const ZStream& before = snapshot.before_stream.stream;
    const ZStream& after = snapshot.after_stream.stream;

    if (snapshot.result != 0)
        return false;
    if (after.state != 0)
        return false;
    if (!same_stream_prefix(before, after))
        return false;
    if (after.zfree == before.zfree &&
        (item.mutation == M_ZFREE || item.mutation == M_ALL))
        return false;
    if (after.zfree != before.zfree &&
        item.mutation != M_ZFREE && item.mutation != M_ALL)
        return false;
    if (after.opaque == before.opaque &&
        (item.mutation == M_STATE_OPAQUE || item.mutation == M_ALL))
        return false;
    if (after.opaque != before.opaque &&
        item.mutation != M_STATE_OPAQUE && item.mutation != M_ALL)
        return false;

    const InflateState& state1_before = snapshot.before_state1.state;
    const InflateState& state1_after = snapshot.after_state1.state;
    if (!same_state_prefix(state1_before, state1_after))
        return false;

    void* expected_window = item.has_window ? reinterpret_cast<void*>(WINDOW0) : 0;
    if (item.mutation == M_WINDOW || item.mutation == M_ALL)
        expected_window = reinterpret_cast<void*>(WINDOW_MUT);
    if (state1_after.window != expected_window)
        return false;

    if (!same_bytes(&snapshot.before_state2, &snapshot.after_state2, sizeof(StateFixture)))
        return false;

    if (!guard_is(snapshot.after_stream.guard, sizeof(snapshot.after_stream.guard), 0xa5))
        return false;
    if (!guard_is(snapshot.after_state1.guard, sizeof(snapshot.after_state1.guard), 0x5a))
        return false;
    if (!guard_is(snapshot.after_state2.guard, sizeof(snapshot.after_state2.guard), 0x3c))
        return false;

    void* state1_address = &g_state_fixture.state;
    void* state2_address = &g_state2_fixture.state;

    if (item.has_window) {
        if (snapshot.call_count != 2)
            return false;
        if (!call_is(snapshot.calls[0], 1, OPAQUE0, reinterpret_cast<void*>(WINDOW0)))
            return false;
        switch (item.mutation) {
        case M_STATE_OPAQUE:
            return call_is(snapshot.calls[1], 1, OPAQUE1, state2_address);
        case M_ZFREE:
            return call_is(snapshot.calls[1], 2, OPAQUE0, state1_address);
        case M_STATE_NULL:
            return call_is(snapshot.calls[1], 1, OPAQUE0, 0);
        case M_ALL:
            return call_is(snapshot.calls[1], 2, OPAQUE1, state2_address);
        case M_WINDOW:
        case M_NONE:
        default:
            return call_is(snapshot.calls[1], 1, OPAQUE0, state1_address);
        }
    }

    if (snapshot.call_count != 1)
        return false;
    return call_is(snapshot.calls[0], 1, OPAQUE0, state1_address);
}

static int fail(const char* name)
{
    unsigned length = 0;
    while (name[length] != 0)
        ++length;
    test_write(name, length);
    test_write("\n", 1);
    return 1;
}

} // namespace

extern "C" int test_main()
{
    const unsigned count = sizeof(g_cases) / sizeof(g_cases[0]);
    for (unsigned i = 0; i < count; ++i) {
        const Case& item = g_cases[i];
        Snapshot expected;
        Snapshot actual;

        run_case(true, item, expected);
        run_case(false, item, actual);

        if (!same_snapshot(expected, actual))
            return fail(item.name);

        if (item.kind == K_NORMAL) {
            if (!check_success(item, expected))
                return fail(item.name);
        } else {
            if (!check_failure(expected))
                return fail(item.name);
        }
    }
    return 0;
}
