#include "impl.hpp"
#include <stddef.h>

// ---------------------------------------------------------------------------
// Accepted original reference routines, linked at their original addresses.
// The target 0x576e80 is a compiler-internal convention: ECX = output slot,
// EDX = left operand, [EBP+8] = right operand, caller removes the stack word.
// GCC cannot spell that combination directly, so regparm(3) is used with an
// unused EAX first parameter and the arguments reordered to place the left
// operand in EDX, the output in ECX and the right operand on the stack.
// ---------------------------------------------------------------------------
extern "C" NarrowString* original_http_request_header_append(
    void*, NarrowString*, NarrowString*, NarrowString*)
    __attribute__((regparm(3)));
extern "C" NarrowString* __attribute__((thiscall))
original_narrow_append_substring(NarrowString*, const NarrowString*,
                                 uint32_t, uint32_t);
extern "C" NarrowString* __attribute__((thiscall))
original_narrow_insert_string_range(NarrowString*, uint32_t,
                                    const NarrowString*, uint32_t, uint32_t);
extern "C" NarrowString* __attribute__((thiscall))
original_narrow_move_construct(NarrowString*, NarrowString*);

// Trusted freestanding test runtime.
extern "C" int test_install_fs(void*);
extern "C" unsigned test_get_fs_head();
extern "C" void test_write(const char*, unsigned);

// No 32-bit C/C++ runtime is linked.  The original append helper reaches the
// six-byte memcpy thunk at 0x8f8d66, which jumps through IAT slot 0x92d494.
extern "C" void* memcpy(void* dst, const void* src, size_t count) {
    unsigned char* d = static_cast<unsigned char*>(dst);
    const unsigned char* s = static_cast<const unsigned char*>(src);
    for (size_t i = 0; i < count; ++i) d[i] = s[i];
    return dst;
}
extern "C" void* memset(void* dst, int value, size_t count) {
    unsigned char* d = static_cast<unsigned char*>(dst);
    for (size_t i = 0; i < count; ++i) d[i] = static_cast<unsigned char>(value);
    return dst;
}

typedef void* (*CopyCallback)(void*, const void*, size_t);
CopyCallback test_memcpy_import
    __attribute__((section(".test_iat"), used, aligned(4))) = memcpy;

// ---------------------------------------------------------------------------
// Instrumented member adapters.  The recovered function and the original both
// call the accepted helpers; path A and the zero-count path B are direct
// original-helper calls.  The non-growing prepend (path B with a nonempty left
// operand) needs the insert helper's memmove IAT 0x92d4a4, for which this task
// supplies no trusted binding, so those cases use a readable test double.
// ---------------------------------------------------------------------------
static unsigned g_append_calls;
static unsigned g_insert_calls;
static unsigned g_move_calls;
static unsigned g_insert_original_calls;
static unsigned g_insert_double_calls;
static const NarrowString* g_append_source;
static uint32_t g_append_position;
static uint32_t g_append_count;
static uint32_t g_insert_position;
static const NarrowString* g_insert_source;
static uint32_t g_insert_source_position;
static uint32_t g_insert_count;
static NarrowString* g_move_source;

static void reset_log() {
    g_append_calls = 0;
    g_insert_calls = 0;
    g_move_calls = 0;
    g_insert_original_calls = 0;
    g_insert_double_calls = 0;
    g_append_source = 0;
    g_append_position = 0;
    g_append_count = 0;
    g_insert_position = 0;
    g_insert_source = 0;
    g_insert_source_position = 0;
    g_insert_count = 0;
    g_move_source = 0;
}

static char* string_data(NarrowString* s) {
    return s->capacity < 16 ? s->storage.local : s->storage.heap;
}

// Readable test double for 0x47ac40 restricted to the shapes reached here:
// a distinct source, a non-growing destination, and a caller-supplied position.
static NarrowString* test_insert_string_range(NarrowString* self,
                                              uint32_t position,
                                              const NarrowString* source,
                                              uint32_t source_position,
                                              uint32_t count) {
    if (position > self->length || source_position > source->length) {
        __builtin_trap();
    }
    uint32_t copied = source->length - source_position;
    if (copied > count) copied = count;
    if (copied == 0) return self;
    if (self->capacity - self->length < copied) {
        __builtin_trap();  // Growth needs allocator imports outside this test.
    }
    char* destination = string_data(self);
    const char* from = source->capacity < 16 ? source->storage.local
                                             : source->storage.heap;
    for (uint32_t i = self->length; i > position; --i) {
        destination[i - 1 + copied] = destination[i - 1];
    }
    for (uint32_t i = 0; i < copied; ++i) {
        destination[position + i] = from[source_position + i];
    }
    self->length += copied;
    destination[self->length] = 0;
    return self;
}

NarrowString* RIFF_THISCALL NarrowString::append_substring(
    const NarrowString* source, uint32_t position, uint32_t count) {
    ++g_append_calls;
    g_append_source = source;
    g_append_position = position;
    g_append_count = count;
    return original_narrow_append_substring(this, source, position, count);
}

NarrowString* RIFF_THISCALL NarrowString::insert_string_range(
    uint32_t position, const NarrowString* source, uint32_t source_position,
    uint32_t count) {
    ++g_insert_calls;
    g_insert_position = position;
    g_insert_source = source;
    g_insert_source_position = source_position;
    g_insert_count = count;
    if (source->length == 0) {
        ++g_insert_original_calls;
        return original_narrow_insert_string_range(
            this, position, source, source_position, count);
    }
    ++g_insert_double_calls;
    return test_insert_string_range(this, position, source, source_position,
                                    count);
}

NarrowString* RIFF_THISCALL NarrowString::move_construct(NarrowString* source) {
    ++g_move_calls;
    g_move_source = source;
    return original_narrow_move_construct(this, source);
}

// ---------------------------------------------------------------------------
// Fixtures and independent expected-state checks.
// ---------------------------------------------------------------------------
struct Fixture {
    uint32_t guard_before[4];
    NarrowString out;
    NarrowString left;
    NarrowString right;
    char left_heap[256];
    char right_heap[256];
    uint32_t guard_after[4];
};

struct Config {
    uint32_t left_length;
    uint32_t left_capacity;
    bool left_heap;
    uint32_t right_length;
    uint32_t right_capacity;
    bool right_heap;
    uint32_t seed;
};

enum {
    PATH_APPEND = 0,
    PATH_INSERT_EMPTY = 1,
    PATH_INSERT_COPY = 2,
    PATH_GROW_APPEND = 3
};

static int path_of(const Config& c) {
    const uint32_t left_spare = c.left_capacity - c.left_length;
    if (c.right_length <= left_spare) return PATH_APPEND;
    const uint32_t right_spare = c.right_capacity - c.right_length;
    if (right_spare >= c.left_length) {
        return c.left_length == 0 ? PATH_INSERT_EMPTY : PATH_INSERT_COPY;
    }
    return PATH_GROW_APPEND;
}

static void fill_bytes(void* dst, unsigned count, unsigned seed) {
    unsigned char* d = static_cast<unsigned char*>(dst);
    for (unsigned i = 0; i < count; ++i) {
        d[i] = static_cast<unsigned char>(seed + i * 37u + (i >> 3) * 11u);
    }
}

static unsigned char payload_byte(unsigned index, unsigned seed) {
    return static_cast<unsigned char>(1u + ((seed * 13u + index * 7u) % 254u));
}

static void set_heap(NarrowString& s, char* heap, uint32_t length,
                     uint32_t capacity, unsigned seed) {
    fill_bytes(heap, 256, seed);
    fill_bytes(&s.storage.local, 16, seed ^ 0x5bu);
    s.storage.heap = heap;
    s.length = length;
    s.capacity = capacity;
    for (uint32_t i = 0; i < length; ++i) {
        heap[i] = static_cast<char>(payload_byte(i, seed));
    }
    heap[length] = 0;
}

static void set_inline(NarrowString& s, uint32_t length, unsigned seed) {
    fill_bytes(&s.storage.local, 16, seed ^ 0x33u);
    s.length = length;
    s.capacity = 15;
    for (uint32_t i = 0; i < length; ++i) {
        s.storage.local[i] = static_cast<char>(payload_byte(i, seed));
    }
    s.storage.local[length] = 0;
}

static void init_fixture(Fixture& f, const Config& c) {
    fill_bytes(&f, sizeof(f), 0x9du);
    for (unsigned i = 0; i < 4; ++i) {
        f.guard_before[i] = 0xb0b00000u + i;
        f.guard_after[i] = 0xa0a00000u + i;
    }
    fill_bytes(&f.out, sizeof(f.out), 0x6cu);
    if (c.left_heap) {
        set_heap(f.left, f.left_heap, c.left_length, c.left_capacity,
                 c.seed + 1u);
    } else {
        set_inline(f.left, c.left_length, c.seed + 1u);
    }
    if (c.right_heap) {
        set_heap(f.right, f.right_heap, c.right_length, c.right_capacity,
                 c.seed + 2u);
    } else {
        set_inline(f.right, c.right_length, c.seed + 2u);
    }
}

// Raw bytes captured before the call.  (Copying Fixture values would copy heap
// pointers that no longer designate the copy's own backing arrays.)
struct Raw {
    unsigned char out_storage[16];
    unsigned char left_storage[16];
    unsigned char right_storage[16];
    unsigned char left_heap[256];
    unsigned char right_heap[256];
    uint32_t guard_before[4];
    uint32_t guard_after[4];
};

static void capture_raw(const Fixture& f, Raw& r) {
    memcpy(r.out_storage, &f.out.storage, 16);
    memcpy(r.left_storage, &f.left.storage, 16);
    memcpy(r.right_storage, &f.right.storage, 16);
    memcpy(r.left_heap, f.left_heap, 256);
    memcpy(r.right_heap, f.right_heap, 256);
    memcpy(r.guard_before, f.guard_before, 16);
    memcpy(r.guard_after, f.guard_after, 16);
}

struct Snapshot {
    uint32_t words[3][6];  // storage words 0..3, length, capacity
    unsigned char left_heap[256];
    unsigned char right_heap[256];
    uint32_t guard_before[4];
    uint32_t guard_after[4];
};

static uint32_t canon_word(const Fixture& f, uint32_t value) {
    const uint32_t left = static_cast<uint32_t>(
        reinterpret_cast<uintptr_t>(f.left_heap));
    const uint32_t right = static_cast<uint32_t>(
        reinterpret_cast<uintptr_t>(f.right_heap));
    if (value == left) return 0x11111111u;
    if (value == right) return 0x22222222u;
    return value;
}

static void take_snapshot(const Fixture& f, Snapshot& s) {
    const NarrowString* objects[3] = { &f.out, &f.left, &f.right };
    for (unsigned k = 0; k < 3; ++k) {
        for (unsigned i = 0; i < 4; ++i) {
            uint32_t word;
            memcpy(&word, objects[k]->storage.local + i * 4, 4);
            s.words[k][i] = canon_word(f, word);
        }
        s.words[k][4] = objects[k]->length;
        s.words[k][5] = objects[k]->capacity;
    }
    memcpy(s.left_heap, f.left_heap, 256);
    memcpy(s.right_heap, f.right_heap, 256);
    memcpy(s.guard_before, f.guard_before, 16);
    memcpy(s.guard_after, f.guard_after, 16);
}

static bool bytes_equal(const void* a, const void* b, unsigned count) {
    const unsigned char* x = static_cast<const unsigned char*>(a);
    const unsigned char* y = static_cast<const unsigned char*>(b);
    for (unsigned i = 0; i < count; ++i) {
        if (x[i] != y[i]) return false;
    }
    return true;
}

static bool storage_word_is_zero(const NarrowString& s) {
    uint32_t word;
    memcpy(&word, s.storage.local, 4);
    return word == 0;
}

static int check_guards(const Fixture& f, const Raw& r) {
    if (!bytes_equal(f.guard_before, r.guard_before, 16)) return 60;
    if (!bytes_equal(f.guard_after, r.guard_after, 16)) return 61;
    return 0;
}

// Independent expected result for both reuse policies.  The selected source
// buffer becomes the output buffer and is reset to the empty inline state.
static int check_expected(const Fixture& f, const Raw& r, const Config& c,
                          int path) {
    const uint32_t total = c.left_length + c.right_length;
    if (path == PATH_APPEND) {
        if (f.out.storage.heap != f.left_heap) return 1;
        if (f.out.length != total) return 2;
        if (f.out.capacity != c.left_capacity) return 3;
        if (!bytes_equal(f.out.storage.local + 4, r.out_storage + 4, 12))
            return 4;

        if (f.left.length != 0 || f.left.capacity != 15) return 5;
        if (!storage_word_is_zero(f.left)) return 6;
        if (!bytes_equal(f.left.storage.local + 4, r.left_storage + 4, 12))
            return 7;

        if (f.right.length != c.right_length ||
            f.right.capacity != c.right_capacity) return 8;
        if (c.right_heap) {
            if (f.right.storage.heap != f.right_heap) return 9;
            if (!bytes_equal(f.right.storage.local + 4, r.right_storage + 4, 12))
                return 9;
        } else {
            if (!bytes_equal(&f.right.storage, r.right_storage, 16)) return 9;
        }

        for (uint32_t i = 0; i < c.left_length; ++i) {
            if (static_cast<unsigned char>(f.left_heap[i]) != r.left_heap[i])
                return 10;
        }
        for (uint32_t i = 0; i < c.right_length; ++i) {
            const unsigned char expected_byte = c.right_heap
                ? r.right_heap[i] : r.right_storage[i];
            if (static_cast<unsigned char>(f.left_heap[c.left_length + i]) !=
                expected_byte) return 11;
        }
        if (f.left_heap[total] != 0) return 12;
        for (uint32_t i = total + 1; i < 256; ++i) {
            if (static_cast<unsigned char>(f.left_heap[i]) != r.left_heap[i])
                return 13;
        }
        if (!bytes_equal(f.right_heap, r.right_heap, 256)) return 14;
    } else {
        if (f.out.storage.heap != f.right_heap) return 21;
        if (f.out.length != total) return 22;
        if (f.out.capacity != c.right_capacity) return 23;
        if (!bytes_equal(f.out.storage.local + 4, r.out_storage + 4, 12))
            return 24;

        if (f.right.length != 0 || f.right.capacity != 15) return 25;
        if (!storage_word_is_zero(f.right)) return 26;
        if (!bytes_equal(f.right.storage.local + 4, r.right_storage + 4, 12))
            return 27;

        if (f.left.length != c.left_length ||
            f.left.capacity != c.left_capacity) return 28;
        if (c.left_heap) {
            if (f.left.storage.heap != f.left_heap) return 29;
            if (!bytes_equal(f.left.storage.local + 4, r.left_storage + 4, 12))
                return 29;
        } else {
            if (!bytes_equal(&f.left.storage, r.left_storage, 16)) return 29;
        }

        for (uint32_t i = 0; i < c.left_length; ++i) {
            const unsigned char expected_byte = c.left_heap
                ? r.left_heap[i] : r.left_storage[i];
            if (static_cast<unsigned char>(f.right_heap[i]) != expected_byte)
                return 30;
        }
        for (uint32_t i = 0; i < c.right_length; ++i) {
            const unsigned char expected_byte = c.right_heap
                ? r.right_heap[i] : r.right_storage[i];
            if (static_cast<unsigned char>(f.right_heap[c.left_length + i]) !=
                expected_byte) return 31;
        }
        if (f.right_heap[total] != 0) return 32;
        for (uint32_t i = total + 1; i < 256; ++i) {
            if (static_cast<unsigned char>(f.right_heap[i]) != r.right_heap[i])
                return 33;
        }
        if (!bytes_equal(f.left_heap, r.left_heap, 256)) return 34;
    }
    return check_guards(f, r);
}

static int check_log(const Fixture& f, int path) {
    if (path == PATH_APPEND) {
        if (g_append_calls != 1 || g_insert_calls != 0) return 1;
        if (g_append_source != &f.right) return 2;
        if (g_append_position != 0) return 3;
        if (g_append_count != 0xffffffffu) return 4;
        if (g_move_calls != 1 || g_move_source != &f.left) return 5;
    } else {
        if (g_insert_calls != 1 || g_append_calls != 0) return 6;
        if (g_insert_position != 0) return 7;
        if (g_insert_source != &f.left) return 8;
        if (g_insert_source_position != 0) return 9;
        if (g_insert_count != 0xffffffffu) return 10;
        if (g_move_calls != 1 || g_move_source != &f.right) return 11;
        if (path == PATH_INSERT_EMPTY) {
            if (g_insert_original_calls != 1 || g_insert_double_calls != 0)
                return 12;
        } else {
            if (g_insert_double_calls != 1 || g_insert_original_calls != 0)
                return 13;
        }
    }
    return 0;
}

static unsigned g_fs_head;
static unsigned g_case_index;

static int run_case(const Config& c) {
    const int path = path_of(c);
    if (path == PATH_GROW_APPEND) return 0;  // Growth needs allocator imports.

    Fixture a;
    Fixture b;
    init_fixture(a, c);
    init_fixture(b, c);
    Snapshot sa0;
    Snapshot sb0;
    take_snapshot(a, sa0);
    take_snapshot(b, sb0);
    if (!bytes_equal(&sa0, &sb0, sizeof(sa0))) return 1;

    Raw raw;
    capture_raw(a, raw);

    reset_log();
    NarrowString* result = http_request_header_append(&a.out, &a.left, &a.right);
    if (result != &a.out) return 2;
    if (test_get_fs_head() != g_fs_head) return 3;
    int error = check_expected(a, raw, c, path);
    if (error != 0) return 100 + error;
    error = check_log(a, path);
    if (error != 0) return 200 + error;

    // The non-growing prepend executes the accepted insert helper's memmove IAT
    // (0x92d4a4), which this task does not bind; those cases have independent
    // expected-state coverage above but no direct oracle execution.
    if (path != PATH_INSERT_COPY) {
        NarrowString* original_result =
            original_http_request_header_append(0, &b.left, &b.out, &b.right);
        if (original_result != &b.out) return 4;
        if (test_get_fs_head() != g_fs_head) return 5;
        Snapshot sa1;
        Snapshot sb1;
        take_snapshot(a, sa1);
        take_snapshot(b, sb1);
        if (!bytes_equal(&sa1, &sb1, sizeof(sa1))) return 6;
        error = check_expected(b, raw, c, path);
        if (error != 0) return 300 + error;
    }
    return 0;
}

static int add_case(uint32_t ll, uint32_t lc, bool lh,
                    uint32_t rl, uint32_t rc, bool rh) {
    Config c;
    c.left_length = ll;
    c.left_capacity = lc;
    c.left_heap = lh;
    c.right_length = rl;
    c.right_capacity = rc;
    c.right_heap = rh;
    c.seed = 1u + g_case_index * 17u;
    // An inline left operand cannot be the move source in this harness: the
    // accepted move-construct helper would reach the unbound memmove IAT.
    if (!lh && path_of(c) == PATH_APPEND) {
        ++g_case_index;
        return 0;
    }
    int error = run_case(c);
    if (error != 0) return 1000 + static_cast<int>(g_case_index) * 16 + error;
    ++g_case_index;
    return 0;
}

extern "C" int test_main() {
    static_assert(sizeof(NarrowString) == 24, "original string layout");
    static_assert(sizeof(Fixture) == 616, "fixture layout");

    unsigned fs_storage[16];
    memset(fs_storage, 0, sizeof(fs_storage));
    fs_storage[0] = 0x12345678u;
    if (test_install_fs(fs_storage) != 0) return 1;
    g_fs_head = fs_storage[0];
    if (test_get_fs_head() != g_fs_head) return 2;

    static const uint32_t left_capacities[] = { 16, 17, 24, 31, 40, 64, 120 };
    static const uint32_t right_capacities[] = { 16, 24, 31, 64, 120 };
    static const uint32_t inline_lengths[] = { 0, 1, 2, 7, 15 };

    int error = 0;

    // Left operand heap-backed: append cases (left buffer reuse), insert cases
    // with a nonempty left operand (right buffer reuse, test double), and the
    // zero-count insert boundary.  Growth remains excluded.
    for (unsigned li = 0; li < sizeof(left_capacities) / sizeof(uint32_t);
         ++li) {
        const uint32_t lc = left_capacities[li];
        for (unsigned fi = 0; fi < 3; ++fi) {
            const uint32_t ll = fi == 0 ? 0 : (fi == 1 ? 1 : lc / 2);
            if (ll > lc) continue;
            for (unsigned ri = 0;
                 ri < sizeof(right_capacities) / sizeof(uint32_t); ++ri) {
                const uint32_t rc = right_capacities[ri];
                for (unsigned k = 0; k < 6; ++k) {
                    uint32_t rl;
                    if (k == 0) rl = 0;
                    else if (k == 1) rl = 1;
                    else if (k == 2) rl = 2;
                    else if (k == 3) rl = rc / 2;
                    else if (k == 4) rl = rc - 1;
                    else rl = rc;
                    if (rl > rc) continue;
                    error = add_case(ll, lc, true, rl, rc, true);
                    if (error != 0) return error;
                }
            }
            for (unsigned k = 0; k < sizeof(inline_lengths) / sizeof(uint32_t);
                 ++k) {
                error = add_case(ll, lc, true, inline_lengths[k], 15, false);
                if (error != 0) return error;
            }
        }
    }

    // Left operand inline: only insert results are usable here, because an
    // inline move source would require the unbound memmove IAT.  This covers
    // both zero-count and real prepends into a heap-backed right operand.
    static const uint32_t inline_left_lengths[] = { 0, 1, 2, 7, 15 };
    for (unsigned li = 0;
         li < sizeof(inline_left_lengths) / sizeof(uint32_t); ++li) {
        const uint32_t ll = inline_left_lengths[li];
        for (unsigned ri = 0; ri < sizeof(right_capacities) / sizeof(uint32_t);
             ++ri) {
            const uint32_t rc = right_capacities[ri];
            for (unsigned k = 0; k < 6; ++k) {
                uint32_t rl;
                if (k == 0) rl = 0;
                else if (k == 1) rl = 1;
                else if (k == 2) rl = 2;
                else if (k == 3) rl = rc / 2;
                else if (k == 4) rl = rc - 1;
                else rl = rc;
                if (rl > rc) continue;
                error = add_case(ll, 15, false, rl, rc, true);
                if (error != 0) return error;
            }
        }
    }

    // Explicit branch boundaries.
    error = add_case(0, 16, true, 16, 16, true);   // append, right fills spare
    if (error != 0) return error;
    error = add_case(0, 16, true, 17, 17, true);   // zero-count insert
    if (error != 0) return error;
    error = add_case(15, 16, true, 1, 15, false);  // append, spare == 1
    if (error != 0) return error;
    error = add_case(15, 16, true, 2, 17, true);   // insert boundary spare == 15
    if (error != 0) return error;
    error = add_case(8, 16, true, 9, 17, true);    // insert boundary spare == 8
    if (error != 0) return error;
    error = add_case(8, 16, true, 8, 16, true);    // append boundary spare == 8
    if (error != 0) return error;
    error = add_case(0, 31, true, 0, 15, false);   // empty + empty
    if (error != 0) return error;
    error = add_case(31, 31, true, 0, 15, false);  // full left + empty right
    if (error != 0) return error;

    const char message[] =
        "http_request_header_append: differential append/insert cases passed\n";
    test_write(message, sizeof(message) - 1);
    return 0;
}
