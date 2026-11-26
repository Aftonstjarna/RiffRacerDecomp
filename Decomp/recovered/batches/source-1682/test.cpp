/* GCC/i386 freestanding behavioral harness for the assigned routine.
   The oracle is the accepted original assembly at 0x5a07d0.  The recovered
   member is called through its normal GCC C++ ABI; the oracle is declared
   with the MSVC-style thiscall ABI it was built with (ECX = this, hidden
   iterator return pointer and two range pointers on the stack, RET 0xc). */
#include "impl.hpp"
#include <stddef.h>

extern "C" void test_write(const char*, unsigned);

extern "C" void __attribute__((thiscall))
original_http_response_string_assign(NarrowString*, NarrowStringIterator*,
                                     const char*, const char*);
extern "C" NarrowString* __attribute__((thiscall))
original_narrow_erase(NarrowString*, uint32_t, uint32_t);

/* Test-only dependency doubles (never recovered bytes). */
extern "C" void* memcpy(void* d, const void* s, size_t n) {
    unsigned char* out = static_cast<unsigned char*>(d);
    const unsigned char* in = static_cast<const unsigned char*>(s);
    for (size_t i = 0; i < n; ++i) out[i] = in[i];
    return d;
}
extern "C" void* memset(void* d, int v, size_t n) {
    unsigned char* out = static_cast<unsigned char*>(d);
    for (size_t i = 0; i < n; ++i) out[i] = static_cast<unsigned char>(v);
    return d;
}
static void move_bytes(char* d, const char* s, uint32_t n) {
    if (d < s) {
        for (uint32_t i = 0; i < n; ++i) d[i] = s[i];
    } else if (d > s) {
        for (uint32_t i = n; i != 0; --i) d[i - 1] = s[i - 1];
    }
}
extern "C" void* test_memmove(void* d, const void* s, uint32_t n) {
    move_bytes(static_cast<char*>(d), static_cast<const char*>(s), n);
    return d;
}

static void* jump_state[5];
static uint32_t abort_count;
static const char* abort_message;

static void __attribute__((noreturn)) test_out_of_range(const char* message) {
    ++abort_count;
    abort_message = message;
    __builtin_longjmp(jump_state, 1);
}

/* The audited 4096-byte import fixture.  If the trusted linker places it at
   0x92d000, original_narrow_erase (0x416660, linked because it is listed as
   a reference) can use the slots below; otherwise only non-import paths of
   the oracle are executed. */
extern "C" {
__attribute__((section(".oracle_iat"), aligned(4)))
void* oracle_iat[1024];
}
static const uintptr_t out_of_range_slot = 0x92d16c;
static const uintptr_t memmove_slot = 0x92d4a4;
static bool iat_ready;
static uint32_t original_runs;
static uint32_t shift_runs;

/* 0x416660, the dependency, as a readable test double.  Its accepted
   reference is narrow_erase.S; this follows that disassembly exactly,
   including the early return for count == 0. */
NarrowString* RIFF_THISCALL NarrowString::erase(uint32_t offset,
                                                uint32_t count) {
    if (offset > length)
        test_out_of_range("invalid string position");
    char* base = capacity < 16 ? storage.local : storage.heap;
    const uint32_t remaining = length - offset;
    if (remaining > count) {
        if (count == 0)
            return this;
        move_bytes(base + offset, base + offset + count, remaining - count);
        length -= count;
        base = capacity < 16 ? storage.local : storage.heap;
        base[length] = 0;
        return this;
    }
    length = offset;
    base = capacity < 16 ? storage.local : storage.heap;
    base[offset] = 0;
    return this;
}

struct Fixture {
    uint32_t lead[2];
    NarrowString s;
    uint32_t middle;
    unsigned char backing[96];
    uint32_t trail[2];
};

static char* base_of(Fixture& f) {
    return f.s.capacity < 16 ? f.s.storage.local : f.s.storage.heap;
}

static void init_fixture(Fixture& f, bool heap, uint32_t capacity,
                         uint32_t length) {
    memset(&f, 0xa5, sizeof f);
    f.lead[0] = 0x4c454144u;
    f.lead[1] = 0x11223344u;
    f.middle = 0x55667788u;
    f.trail[0] = 0x99aabbccu;
    f.trail[1] = 0xddeeff00u;
    f.s.capacity = capacity;
    f.s.length = length;
    if (heap)
        f.s.storage.heap = reinterpret_cast<char*>(f.backing) + 8;
    char* p = base_of(f);
    for (uint32_t i = 0; i < length; ++i)
        p[i] = static_cast<char>(i * 37u + 19u);
    p[length] = 0x5a; /* deliberately nonzero old terminator */
}

static void snapshot(const Fixture& f, unsigned char out[sizeof(Fixture)]) {
    memcpy(out, &f, sizeof(Fixture));
    if (f.s.capacity >= 16) {
        const size_t o = offsetof(Fixture, s);
        out[o + 0] = 0;
        out[o + 1] = 0;
        out[o + 2] = 0;
        out[o + 3] = 0;
    }
}

static bool equal_bytes(const unsigned char* a, const unsigned char* b,
                        size_t n) {
    for (size_t i = 0; i < n; ++i)
        if (a[i] != b[i]) return false;
    return true;
}

static uint32_t relative(char* base, char* p) {
    return static_cast<uint32_t>(reinterpret_cast<uintptr_t>(p) -
                                 reinterpret_cast<uintptr_t>(base));
}

/* Independent expected result for the documented semantics. */
static void apply_expected(Fixture& f, uint32_t offset, uint32_t count) {
    char* base = base_of(f);
    const uint32_t remaining = f.s.length - offset;
    if (remaining > count) {
        if (count == 0) return;
        move_bytes(base + offset, base + offset + count, remaining - count);
        f.s.length -= count;
        base_of(f)[f.s.length] = 0;
        return;
    }
    f.s.length = offset;
    base_of(f)[offset] = 0;
}

static bool heap_identity(const Fixture& f) {
    return f.s.storage.heap == reinterpret_cast<const char*>(f.backing) + 8;
}

static bool run_cpp(Fixture& f, const char* first, const char* last,
                    char** iterator) {
    abort_count = 0;
    abort_message = 0;
    if (__builtin_setjmp(jump_state) == 0) {
        NarrowStringIterator it = f.s.erase_range(first, last);
        *iterator = it.pointer;
        return false;
    }
    *iterator = reinterpret_cast<char*>(0x1a2b3c4d);
    return true;
}

static bool run_original(Fixture& f, const char* first, const char* last,
                         char** iterator) {
    abort_count = 0;
    abort_message = 0;
    NarrowStringIterator out(reinterpret_cast<char*>(0x1a2b3c4d));
    if (__builtin_setjmp(jump_state) == 0) {
        original_http_response_string_assign(&f.s, &out, first, last);
        *iterator = out.pointer;
        return false;
    }
    *iterator = reinterpret_cast<char*>(0x1a2b3c4d);
    return true;
}

enum Mode {
    ValidRange = 0,  /* first = base+off, last = base+off+count (clamped) */
    NullLast = 1,    /* first valid, last = null -> count 0 */
    NullFirst = 2,   /* first = null, last valid -> offset 0, huge count */
    BothNull = 3,    /* both null -> offset 0, count 0 */
    Reversed = 4,    /* last before first -> wrapped huge count */
    Invalid = 5      /* first beyond the length -> delegated abort */
};

struct Case {
    bool heap;
    uint32_t capacity;
    uint32_t length;
    uint32_t offset;
    uint32_t count;
    Mode mode;
};

/* Returns 0 on success, otherwise a nonzero failure code. */
static int one_case(const Case& c, uint32_t index) {
    Fixture a, b, e;
    init_fixture(a, c.heap, c.capacity, c.length);
    init_fixture(b, c.heap, c.capacity, c.length);
    init_fixture(e, c.heap, c.capacity, c.length);

    char* abase = base_of(a);
    char* bbase = base_of(b);

    const char* afirst = 0;
    const char* alast = 0;
    const char* bfirst = 0;
    const char* blast = 0;

    uint32_t eff_offset = 0;
    uint32_t eff_count = 0;
    bool abort_expected = false;

    switch (c.mode) {
    case ValidRange: {
        uint32_t capped = c.count;
        if (capped > c.capacity - c.offset) capped = c.capacity - c.offset;
        afirst = abase + c.offset;
        alast = afirst + capped;
        bfirst = bbase + c.offset;
        blast = bfirst + capped;
        eff_offset = c.offset;
        eff_count = capped;
        break;
    }
    case NullLast:
        afirst = abase + c.offset;
        bfirst = bbase + c.offset;
        eff_offset = c.offset;
        eff_count = 0;
        break;
    case NullFirst:
        alast = abase + c.length;
        blast = bbase + c.length;
        eff_offset = 0;
        eff_count = 0xffffffffu; /* absolute pointer value is larger still */
        break;
    case BothNull:
        eff_offset = 0;
        eff_count = 0;
        break;
    case Reversed: {
        uint32_t back = c.offset >= 2 ? c.offset - 2 : 0;
        afirst = abase + c.offset;
        alast = abase + back;
        bfirst = bbase + c.offset;
        blast = bbase + back;
        eff_offset = c.offset;
        eff_count = static_cast<uint32_t>(0u - (c.offset - back));
        break;
    }
    case Invalid:
    default:
        afirst = abase + c.length + 1;
        alast = afirst;
        bfirst = bbase + c.length + 1;
        blast = bfirst;
        eff_offset = c.length + 1;
        eff_count = 0;
        abort_expected = true;
        break;
    }

    if (!abort_expected) {
        apply_expected(e, eff_offset, eff_count);
        if (c.heap && !heap_identity(e)) return 100 + (int)index;
    }

    char* cpp_iterator = 0;
    const bool cpp_aborted = run_cpp(a, afirst, alast, &cpp_iterator);
    if (cpp_aborted != abort_expected) return 200 + (int)index;
    if (abort_count != (abort_expected ? 1u : 0u)) return 250 + (int)index;
    if (c.heap && !heap_identity(a)) return 300 + (int)index;

    unsigned char sa[sizeof(Fixture)];
    unsigned char se[sizeof(Fixture)];
    snapshot(a, sa);
    snapshot(e, se);
    if (!equal_bytes(sa, se, sizeof(Fixture))) return 400 + (int)index;

    if (abort_expected) {
        if (cpp_iterator != reinterpret_cast<char*>(0x1a2b3c4d))
            return 500 + (int)index;
    } else if (relative(abase, cpp_iterator) != eff_offset) {
        return 600 + (int)index;
    }

    /* Direct comparison with the original whenever its erase path does not
       need the unavailable imports.  A nonempty interior deletion calls the
       memmove import; an invalid offset calls the out-of-range import. */
    const bool shift_path = !abort_expected && eff_count != 0 &&
                            (c.length - eff_offset) > eff_count;
    const bool can_run_original =
        iat_ready || (!abort_expected && !shift_path);
    if (!can_run_original) return 0;

    ++original_runs;
    if (shift_path) ++shift_runs;
    char* original_iterator = 0;
    const bool original_aborted =
        run_original(b, bfirst, blast, &original_iterator);
    if (original_aborted != abort_expected) return 700 + (int)index;
    if (c.heap && !heap_identity(b)) return 800 + (int)index;

    unsigned char sb[sizeof(Fixture)];
    snapshot(b, sb);
    if (!equal_bytes(sa, sb, sizeof(Fixture))) return 900 + (int)index;

    if (abort_expected) {
        if (original_iterator != reinterpret_cast<char*>(0x1a2b3c4d))
            return 1000 + (int)index;
        if (abort_count != 1) return 1100 + (int)index;
    } else if (relative(bbase, original_iterator) != eff_offset) {
        return 1200 + (int)index;
    }
    return 0;
}

static bool length_selected(uint32_t length, uint32_t capacity) {
    if (capacity <= 16) return true;
    const uint32_t picks[] = {0, 1, 2, 3, 7, 15, 16, capacity / 2,
                              capacity - 2, capacity - 1, capacity};
    for (unsigned i = 0; i < sizeof(picks) / sizeof(picks[0]); ++i)
        if (length == picks[i]) return true;
    return false;
}

static bool offset_selected(uint32_t offset, uint32_t length) {
    if (length <= 8) return true;
    const uint32_t picks[] = {0, 1, 2, length / 2, length - 2, length - 1,
                              length};
    for (unsigned i = 0; i < sizeof(picks) / sizeof(picks[0]); ++i)
        if (offset == picks[i]) return true;
    return false;
}

static bool count_selected(uint32_t count, uint32_t remaining,
                           uint32_t capacity) {
    const uint32_t picks[] = {0, 1, 2, remaining / 2, remaining,
                              remaining + 1, capacity};
    for (unsigned i = 0; i < sizeof(picks) / sizeof(picks[0]); ++i)
        if (count == picks[i]) return true;
    if (remaining != 0 && count == remaining - 1) return true;
    if (count == 0xffffffffu) return true;
    return false;
}

/* With the import fixture mapped, compare the C++ erase double used by the
   recovered path with the accepted narrow-erase reference (0x416660).  This
   checks the dependency contract, not the assigned routine. */
static int check_erase_dependency() {
    uint32_t rng = 0x2468ace0u;
    for (unsigned i = 0; i < 600; ++i) {
        rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
        const uint32_t capacity = (rng & 1u) ? 15u : ((rng & 2u) ? 31u : 63u);
        const bool heap = capacity >= 16;
        rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
        const uint32_t length = rng % (capacity + 1);
        rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
        const uint32_t offset = length ? rng % (length + 1) : 0;
        rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
        const uint32_t room = capacity - offset;
        const uint32_t count = room ? rng % (room + 1) : 0;
        const bool shift = (length - offset) > count && count != 0;
        if (shift && !iat_ready) continue;

        Fixture a, b;
        init_fixture(a, heap, capacity, length);
        init_fixture(b, heap, capacity, length);

        abort_count = 0;
        if (__builtin_setjmp(jump_state) == 0) a.s.erase(offset, count);
        else return 1400 + (int)i;
        abort_count = 0;
        if (__builtin_setjmp(jump_state) == 0)
            original_narrow_erase(&b.s, offset, count);
        else return 1500 + (int)i;

        if (heap && (!heap_identity(a) || !heap_identity(b)))
            return 1600 + (int)i;
        unsigned char sa[sizeof(Fixture)];
        unsigned char sb[sizeof(Fixture)];
        snapshot(a, sa);
        snapshot(b, sb);
        if (!equal_bytes(sa, sb, sizeof(Fixture))) return 1700 + (int)i;
    }
    return 0;
}

extern "C" int test_main() {
    static_assert(sizeof(NarrowString) == 24, "original x86 layout");
    static_assert(offsetof(NarrowString, length) == 16, "length");
    static_assert(offsetof(NarrowString, capacity) == 20, "capacity");
    static_assert(sizeof(NarrowStringIterator) == 4, "iterator payload");

    iat_ready = reinterpret_cast<uintptr_t>(oracle_iat) == 0x92d000u;
    if (iat_ready) {
        oracle_iat[(out_of_range_slot - 0x92d000u) / 4] =
            reinterpret_cast<void*>(&test_out_of_range);
        oracle_iat[(memmove_slot - 0x92d000u) / 4] =
            reinterpret_cast<void*>(&test_memmove);
    }

    static const uint32_t capacities[] = {15u, 16u, 31u, 63u};
    uint32_t index = 0;

    for (unsigned h = 0; h < 2; ++h) {
        for (unsigned ci = 0; ci < 4; ++ci) {
            const uint32_t capacity = capacities[ci];
            const bool heap = capacity >= 16;
            if (heap && h == 0) continue;
            if (!heap && h != 0) continue;
            for (uint32_t length = 0; length <= capacity; ++length) {
                if (!length_selected(length, capacity)) continue;
                for (uint32_t offset = 0; offset <= length; ++offset) {
                    if (!offset_selected(offset, length)) continue;
                    const uint32_t remaining = length - offset;
                    static const uint32_t extra[] = {0, 1, 2, 0xffffffffu};
                    for (unsigned x = 0; x < 4; ++x) {
                        const uint32_t count = extra[x];
                        Case c;
                        c.heap = heap;
                        c.capacity = capacity;
                        c.length = length;
                        c.offset = offset;
                        c.count = count;
                        c.mode = ValidRange;
                        int r = one_case(c, index++);
                        if (r) return r;
                    }
                    for (uint32_t count = 0; count <= remaining + 1; ++count) {
                        if (!count_selected(count, remaining, capacity) &&
                            count > 4)
                            continue;
                        Case c;
                        c.heap = heap;
                        c.capacity = capacity;
                        c.length = length;
                        c.offset = offset;
                        c.count = count;
                        c.mode = ValidRange;
                        int r = one_case(c, index++);
                        if (r) return r;
                    }
                    Case c;
                    c.heap = heap;
                    c.capacity = capacity;
                    c.length = length;
                    c.offset = offset;
                    c.count = 0;
                    c.mode = NullLast;
                    int r = one_case(c, index++);
                    if (r) return r;
                    c.mode = Reversed;
                    r = one_case(c, index++);
                    if (r) return r;
                }
                Case c;
                c.heap = heap;
                c.capacity = capacity;
                c.length = length;
                c.offset = 0;
                c.count = 0;
                c.mode = NullFirst;
                int r = one_case(c, index++);
                if (r) return r;
                c.mode = BothNull;
                r = one_case(c, index++);
                if (r) return r;
                c.mode = Invalid;
                r = one_case(c, index++);
                if (r) return r;
            }
        }
    }

    /* Deterministic pseudo-random coverage of arbitrary valid ranges. */
    {
        uint32_t rng = 0x13579bdfu;
        for (unsigned i = 0; i < 2000; ++i) {
            rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
            const uint32_t capacity = capacities[rng & 3u];
            const bool heap = capacity >= 16;
            rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
            const uint32_t length = rng % (capacity + 1);
            rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
            const uint32_t offset = length ? rng % (length + 1) : 0;
            rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
            const uint32_t room = capacity - offset;
            const uint32_t count = room ? rng % (room + 1) : 0;
            rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
            Case c;
            c.heap = heap;
            c.capacity = capacity;
            c.length = length;
            c.offset = offset;
            c.count = count;
            const uint32_t pick = rng % 6u;
            c.mode = pick == 0 ? NullLast
                   : pick == 1 ? NullFirst
                   : pick == 2 ? BothNull
                   : pick == 3 ? Reversed
                   : pick == 4 ? Invalid
                   : ValidRange;
            int r = one_case(c, index++);
            if (r) return r;
        }
    }

    if (int r = check_erase_dependency()) return r;
    if (index == 0) return 1300;
    if (original_runs == 0) return 1301;
    if (iat_ready && shift_runs == 0) return 1302;

    if (iat_ready) {
        const char mapped[] =
            "PASS: recovered http-response string range erase matches the "
            "original on inline/heap, empty, null-endpoint, reversed, "
            "truncated, interior-shift and delegated-abort cases using the "
            "mapped 4096-byte .oracle_iat import fixture.\n";
        test_write(mapped, sizeof(mapped) - 1);
    } else {
        const char unmapped[] =
            "PASS: recovered http-response string range erase matches the "
            "original directly on no-op, null-endpoint and truncation cases; "
            "interior shifts and aborts were validated against the independent "
            "model because .oracle_iat was not placed at 0x92d000.\n";
        test_write(unmapped, sizeof(unmapped) - 1);
    }
    return 0;
}
