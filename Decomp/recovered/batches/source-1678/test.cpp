#include "impl.hpp"

#include <stdint.h>
#include <stddef.h>

// GCC behavioral harness.  The target itself is a leaf apart from its call to
// the out-of-scope JSON lookup, so this file supplies both:
//   * a candidate-side thiscall lookup double for JsonDocument::find, and
//   * a test-only thiscall stub in .oracle_lookup for the original's absolute
//     call to 0x5d0d00.
// The stub is only used when a local full-oracle link places it at 0x5d0d00
// (see the link notes below); a normal trusted link leaves it elsewhere and
// the harness reports that concrete limitation instead of calling an
// unmapped address.
//
// Reproducing the local direct comparison (test-only, no recovery bytes):
//   as --32 test_runtime.S -o test_runtime.o
//   as --32 native/json_typed_accessor.S -o reference.o
//   objcopy --rename-section .text=.text.oracle reference.o reference_oracle.o
//   g++ [the fixed -O0 flags] -c impl.cpp -o impl.o
//   g++ [the fixed -O0 flags] -c test.cpp -o test.o
//   ld -m elf_i386 -z noexecstack -e _start -T full_oracle.ld -o test-full.elf
//       test_runtime.o test.o impl.o reference_oracle.o
// full_oracle.ld used for that local run:
//   ENTRY(_start)
//   SECTIONS {
//     .oracle_lookup 0x5d0d00 : { *(.oracle_lookup) }
//     .text.oracle   0x5d0e90 : { *(.text.oracle) }
//     .oracle_rdata  0x92d000 : { *(.oracle_rdata) }
//     . = 0x08048000;
//     .text : { EXCLUDE_FILE(*reference_oracle.o) *(.text .text.*) }
//     .rodata : { *(.rodata .rodata.*) }
//     .data : { *(.data .data.*) }
//     .bss : { *(.bss .bss.*) *(COMMON) }
//   }
// The ordinary trusted link is exactly the same objects without the -T
// placements; it runs every candidate/expectation case and prints LIMIT.

extern "C" void test_write(const char* text, unsigned length);

#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wattributes"
#endif
// Original VA 0x5d0e90, thiscall member: ECX=this, one stack pointer, RET 4.
extern "C" const char* RIFF_THISCALL
original_json_typed_accessor(const riff::JsonDocument* document,
                             const char* path);
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

// Test-owned .rdata copy.  The original miss literal is at VA 0x9998bc, i.e.
// offset 0x6c8bc from 0x92d000.  It is a zero byte followed by the unrelated
// "generic" string.  Exact size 0xe0000, as used by the accepted shader
// fixtures.  A local full-oracle link maps this section at 0x92d000.
unsigned char oracle_rdata[0xe0000]
    __attribute__((section(".oracle_rdata"), used, aligned(4)));

// Test-only implementation of the original 0x5d0d00 thiscall lookup.  It is
// placed at 0x5d0d00 only by the local full-oracle link; it is a controlled
// dependency double, not recovered JSON behavior.
extern "C" const riff::JsonValue* RIFF_THISCALL
oracle_lookup_stub(const riff::JsonDocument*, const char*);

static const riff::JsonValue* g_lookup_result;
static unsigned g_candidate_calls;
static unsigned g_oracle_calls;
static const riff::JsonDocument* g_candidate_this;
static const riff::JsonDocument* g_oracle_this;
static const char* g_candidate_path;
static const char* g_oracle_path;
static const char* g_candidate_fallback;

// Candidate-side dependency double.  The original lookup is a thiscall member
// at 0x5d0d00; defining the same member here preserves the call ABI and lets
// the harness control every lookup outcome without recovering 0x5d0d00.
const riff::JsonValue* RIFF_THISCALL
riff::JsonDocument::find(const char* path) const {
    ++g_candidate_calls;
    g_candidate_this = this;
    g_candidate_path = path;
    return g_lookup_result;
}

extern "C" __attribute__((section(".oracle_lookup"), used, noinline))
const riff::JsonValue* RIFF_THISCALL
oracle_lookup_stub(const riff::JsonDocument* document, const char* path) {
    ++g_oracle_calls;
    g_oracle_this = document;
    g_oracle_path = path;
    return g_lookup_result;
}

extern "C" void* memcpy(void* destination, const void* source, size_t count) {
    unsigned char* d = static_cast<unsigned char*>(destination);
    const unsigned char* s = static_cast<const unsigned char*>(source);
    for (size_t i = 0; i < count; ++i) d[i] = s[i];
    return destination;
}

extern "C" void* memset(void* destination, int value, size_t count) {
    unsigned char* d = static_cast<unsigned char*>(destination);
    for (size_t i = 0; i < count; ++i) d[i] = static_cast<unsigned char>(value);
    return destination;
}

struct Fixture {
    uint32_t head[4];
    riff::JsonValue value;
    riff::JsonDocument document;
    char strings[64];
    uint32_t tail[4];
};

static Fixture g_fixture;
static Fixture g_snapshot;

static void copy_bytes(void* destination, const void* source, unsigned count) {
    unsigned char* d = static_cast<unsigned char*>(destination);
    const unsigned char* s = static_cast<const unsigned char*>(source);
    for (unsigned i = 0; i < count; ++i) d[i] = s[i];
}

static bool equal_bytes(const void* left, const void* right, unsigned count) {
    const unsigned char* a = static_cast<const unsigned char*>(left);
    const unsigned char* b = static_cast<const unsigned char*>(right);
    for (unsigned i = 0; i < count; ++i)
        if (a[i] != b[i]) return false;
    return true;
}

static void write_hex(uint32_t value) {
    char text[11];
    text[0] = '0';
    text[1] = 'x';
    for (unsigned i = 0; i < 8; ++i) {
        const unsigned digit = (value >> (28 - i * 4)) & 0xfu;
        text[2 + i] = static_cast<char>(digit < 10 ? '0' + digit
                                                  : 'A' + digit - 10);
    }
    text[10] = '\n';
    test_write(text, 11);
}

static void reset_fixture(unsigned seed) {
    unsigned char* p = reinterpret_cast<unsigned char*>(&g_fixture);
    for (unsigned i = 0; i < sizeof(g_fixture); ++i)
        p[i] = static_cast<unsigned char>(seed * 37u + i * 11u + 0x5a);
    g_fixture.document.root =
        reinterpret_cast<riff::JsonObject*>(static_cast<uintptr_t>(0x12345678u));
    g_fixture.value.type = 0;
    g_fixture.value.payload.raw = 0;
    g_fixture.value.length = 0;
    for (unsigned i = 0; i < sizeof(g_fixture.strings); ++i)
        g_fixture.strings[i] = static_cast<char>(0x41 + (i % 26u));
    g_fixture.strings[0] = 0;
    g_fixture.strings[1] = 'A';
    g_fixture.strings[2] = 'B';
    g_fixture.strings[3] = 'C';
    g_fixture.strings[63] = 0;
}

// Returns true only when the accepted original reference is at its original
// VA, the test lookup stub is at 0x5d0d00, and the sentinel fixture is at
// 0x92d000.  All three are needed before the original may be called; the
// original's call is absolute and cannot be redirected by ordinary linking.
static bool original_available() {
    const bool available =
        reinterpret_cast<uintptr_t>(&original_json_typed_accessor) == 0x5d0e90u &&
        reinterpret_cast<uintptr_t>(&oracle_lookup_stub) == 0x5d0d00u &&
        reinterpret_cast<uintptr_t>(oracle_rdata) == 0x92d000u;
    if (available) oracle_rdata[0x6c8bc] = 0;
    return available;
}

static int run_case(int32_t type, const char* payload, uint32_t length,
                    const char* path, const riff::JsonValue* lookup_result,
                    bool run_original, unsigned seed) {
    reset_fixture(seed);
    g_fixture.value.type = type;
    g_fixture.value.payload.string = payload;
    g_fixture.value.length = length;
    g_lookup_result = lookup_result;
    copy_bytes(&g_snapshot, &g_fixture, static_cast<unsigned>(sizeof g_fixture));

    g_candidate_calls = 0;
    g_candidate_this = 0;
    g_candidate_path = 0;
    const char* candidate = g_fixture.document.get_string(path);
    if (g_candidate_calls != 1) return 10;
    if (g_candidate_this != &g_fixture.document) return 11;
    if (g_candidate_path != path) return 12;

    const char* expected =
        (lookup_result == 0 || lookup_result->type != 2)
            ? g_candidate_fallback
            : lookup_result->payload.string;
    if (candidate != expected) return 13;
    if (!equal_bytes(&g_fixture, &g_snapshot,
                     static_cast<unsigned>(sizeof g_fixture))) return 14;

    // A second call must be identical and still must not write to the document,
    // value, string bytes or guard words.
    const char* candidate_again = g_fixture.document.get_string(path);
    if (g_candidate_calls != 2) return 15;
    if (g_candidate_this != &g_fixture.document) return 16;
    if (g_candidate_path != path) return 17;
    if (candidate_again != candidate) return 18;
    if (!equal_bytes(&g_fixture, &g_snapshot,
                     static_cast<unsigned>(sizeof g_fixture))) return 19;

    if (!run_original) return 0;

    g_oracle_calls = 0;
    g_oracle_this = 0;
    g_oracle_path = 0;
    const char* original =
        original_json_typed_accessor(&g_fixture.document, path);
    if (g_oracle_calls != 1) return 20;
    if (g_oracle_this != &g_fixture.document) return 21;
    if (g_oracle_path != path) return 22;

    if (lookup_result == 0 || lookup_result->type != 2) {
        const char* sentinel =
            reinterpret_cast<const char*>(static_cast<uintptr_t>(0x9998bcu));
        if (original != sentinel) return 23;
        if (original[0] != 0) return 24;
        if (candidate != g_candidate_fallback) return 25;
    } else {
        if (original != lookup_result->payload.string) return 26;
        if (candidate != original) return 27;
    }

    const char* original_again =
        original_json_typed_accessor(&g_fixture.document, path);
    if (g_oracle_calls != 2) return 29;
    if (g_oracle_this != &g_fixture.document) return 30;
    if (g_oracle_path != path) return 31;
    if (original_again != original) return 32;
    if (!equal_bytes(&g_fixture, &g_snapshot,
                     static_cast<unsigned>(sizeof g_fixture))) return 33;
    return 0;
}

static int run_paths(int32_t type, const char* payload, uint32_t length,
                     bool run_original, unsigned seed_base) {
    static const char* const paths[] = { "", "a", "a/b", "very/long/path/value", 0 };
    for (unsigned p = 0; p < sizeof(paths) / sizeof(paths[0]); ++p) {
        const unsigned seed = seed_base + p;
        int result = run_case(type, payload, length, paths[p], 0, run_original, seed);
        if (result != 0) return result;
        result = run_case(type, payload, length, paths[p], &g_fixture.value,
                          run_original, seed + 100u);
        if (result != 0) return result;
    }
    return 0;
}

extern "C" int test_main() {
    // Capture the recovered stable empty-string fallback before running cases.
    reset_fixture(0);
    g_fixture.value.type = 0;
    g_lookup_result = 0;
    g_candidate_calls = 0;
    g_candidate_fallback = g_fixture.document.get_string("");
    if (g_candidate_fallback == 0) return 1;
    if (g_candidate_fallback[0] != 0) return 2;
    if (g_fixture.document.get_string("stability") != g_candidate_fallback) return 3;
    if (g_candidate_calls != 2) return 4;

    const bool run_original = original_available();
    unsigned seed = 1;

    static const int32_t non_string_types[] = {
        -2147483647 - 1, -1, 0, 1, 3, 4, 5, 6, 0x7fffffff, 0x40000000,
        -2147483647
    };
    for (unsigned i = 0;
         i < sizeof(non_string_types) / sizeof(non_string_types[0]); ++i) {
        const int result = run_paths(non_string_types[i], g_fixture.strings, 0,
                                     run_original, seed);
        if (result != 0) { write_hex(static_cast<uint32_t>(result)); return 10 + result; }
        seed += 7u;
    }

    // Type 2 returns the payload pointer verbatim, including null, low,
    // all-ones and the original empty literal.  None of these are dereferenced
    // by the accessor, so they are valid pointer-value cases.
    const char* payloads[8];
    payloads[0] = 0;
    payloads[1] = g_fixture.strings;
    payloads[2] = g_fixture.strings + 1;
    payloads[3] = g_fixture.strings + 2;
    payloads[4] = g_fixture.strings + 63;
    payloads[5] = reinterpret_cast<const char*>(static_cast<uintptr_t>(1u));
    payloads[6] = reinterpret_cast<const char*>(static_cast<uintptr_t>(0xffffffffu));
    payloads[7] = reinterpret_cast<const char*>(static_cast<uintptr_t>(0x9998bcu));
    for (unsigned i = 0; i < sizeof(payloads) / sizeof(payloads[0]); ++i) {
        const int result = run_paths(2, payloads[i], static_cast<uint32_t>(i),
                                     run_original, seed);
        if (result != 0) { write_hex(static_cast<uint32_t>(result)); return 40 + result; }
        seed += 9u;
    }

    // Deterministic mixed sweep over tags, payloads, paths and lookup outcomes.
    uint32_t state = 0x13579bdfu;
    for (unsigned i = 0; i < 512; ++i) {
        state = state * 1664525u + 1013904223u;
        const unsigned type_index = (state >> 8) % 12u;
        int32_t type;
        if (type_index < 11) type = non_string_types[type_index];
        else type = 2;
        state = state * 1664525u + 1013904223u;
        const unsigned payload_index = (state >> 11) % 8u;
        state = state * 1664525u + 1013904223u;
        const unsigned path_index = (state >> 14) % 5u;
        static const char* const paths[] = { "", "a", "a/b", "very/long/path/value", 0 };
        state = state * 1664525u + 1013904223u;
        const bool use_value = (state & 1u) != 0;
        const int result = run_case(type, payloads[payload_index],
                                    state & 0xffffu, paths[path_index],
                                    use_value ? &g_fixture.value : 0,
                                    run_original, 0x2000u + i);
        if (result != 0) { write_hex(static_cast<uint32_t>(result)); return 100 + result; }
    }

    if (run_original) {
        const char passed[] =
            "PASS: original 0x5d0e90 and candidate typed-accessor cases passed\n";
        test_write(passed, static_cast<unsigned>(sizeof(passed) - 1));
    } else {
        const char limit[] =
            "LIMIT: original at 0x5d0e90, test lookup at 0x5d0d00, or "
            ".oracle_rdata at 0x92d000 not mapped; candidate and expected checks ran\n";
        test_write(limit, static_cast<unsigned>(sizeof(limit) - 1));
    }
    return 0;
}
