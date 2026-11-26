#include "impl.hpp"

// Accepted reference assembly oracle, linked at its original VA by the
// trusted harness.  Original VA 0x5c1060; thiscall, one dword stack argument.
extern "C" void __attribute__((thiscall))
original_http_connection_reset(HttpConnection* self, uint32_t value);
extern "C" void test_write(const char* text, unsigned length);

// Test backing storage: the object is placed at a non-zero offset so the
// leading and trailing guard bytes exercise writes outside the known view.
static const unsigned kBufferSize = 0x400;
static const unsigned kObjectOffset = 0x40;
static const unsigned kObjectSize = 0xd8;

static unsigned char recovered_bytes[kBufferSize];
static unsigned char reference_bytes[kBufferSize];
static unsigned char pre_call_bytes[kBufferSize];

static uint32_t next_word(uint32_t* state) {
    *state = *state * 1664525u + 1013904223u;
    return *state;
}

static void fill_pattern(unsigned seed) {
    uint32_t state = seed * 2654435761u + 1u;
    for (unsigned i = 0; i < kBufferSize; ++i) {
        const unsigned char value = static_cast<unsigned char>(next_word(&state) >> 24);
        recovered_bytes[i] = value;
        reference_bytes[i] = value;
    }
}

static void fill_uniform(unsigned char value) {
    for (unsigned i = 0; i < kBufferSize; ++i) {
        recovered_bytes[i] = value;
        reference_bytes[i] = value;
    }
}

static HttpConnection* recovered_object() {
    return reinterpret_cast<HttpConnection*>(recovered_bytes + kObjectOffset);
}

static HttpConnection* reference_object() {
    return reinterpret_cast<HttpConnection*>(reference_bytes + kObjectOffset);
}

// Bytes that the recovered routine is allowed to change: the four written
// fields.  Everything else, including all guards and +0xc0/+0xc8, must keep
// the pattern written by the test.
static bool byte_is_written(unsigned index) {
    if (index < kObjectOffset) return false;
    const unsigned offset = index - kObjectOffset;
    if (offset >= kObjectSize) return false;
    return (offset >= 0x64 && offset < 0x68) ||
           (offset >= 0xc4 && offset < 0xc8) ||
           (offset >= 0xd0 && offset < 0xd1) ||
           (offset >= 0xd4 && offset < 0xd8);
}

static bool run_case(uint32_t value, uint32_t begin, uint32_t cursor,
                     uint32_t capacity, uint8_t flag, uint32_t previous,
                     uint32_t state, unsigned seed) {
    fill_pattern(seed);

    HttpConnection* recovered = recovered_object();
    HttpConnection* reference = reference_object();

    recovered->state_64 = state;
    reference->state_64 = state;
    recovered->buffer_begin_c0 = begin;
    reference->buffer_begin_c0 = begin;
    recovered->buffer_cursor_c4 = cursor;
    reference->buffer_cursor_c4 = cursor;
    recovered->buffer_capacity_c8 = capacity;
    reference->buffer_capacity_c8 = capacity;
    recovered->flag_d0 = flag;
    reference->flag_d0 = flag;
    recovered->value_d4 = previous;
    reference->value_d4 = previous;

    // Snapshot the exact pre-call contents, including the test-overlaid
    // field values, so untouched bytes can be checked independently.
    for (unsigned i = 0; i < kBufferSize; ++i) pre_call_bytes[i] = recovered_bytes[i];

    recovered->reset(value);
    original_http_connection_reset(reference, value);

    // Complete backing-store comparison: every side effect and every
    // untouched byte (guards, padding, neighbours) must agree.
    for (unsigned i = 0; i < kBufferSize; ++i) {
        if (recovered_bytes[i] != reference_bytes[i]) return false;
    }

    // Explicit expected post-state, independent of the oracle.
    if (recovered->buffer_cursor_c4 != begin) return false;
    if (recovered->flag_d0 != 1) return false;
    if (recovered->value_d4 != value) return false;
    if (recovered->state_64 != 0) return false;
    if (recovered->buffer_begin_c0 != begin) return false;
    if (recovered->buffer_capacity_c8 != capacity) return false;

    // Bytes outside the four written fields must be unchanged relative to
    // the exact contents present before the call.
    for (unsigned i = 0; i < kBufferSize; ++i) {
        if (!byte_is_written(i) && recovered_bytes[i] != pre_call_bytes[i]) {
            return false;
        }
    }
    return true;
}

static bool run_uniform_case(uint32_t value, uint32_t begin, uint32_t capacity) {
    fill_uniform(0x5a);
    HttpConnection* recovered = recovered_object();
    HttpConnection* reference = reference_object();
    recovered->state_64 = 0x5a5a5a5a;
    reference->state_64 = 0x5a5a5a5a;
    recovered->buffer_begin_c0 = begin;
    reference->buffer_begin_c0 = begin;
    recovered->buffer_cursor_c4 = 0x5a5a5a5a;
    reference->buffer_cursor_c4 = 0x5a5a5a5a;
    recovered->buffer_capacity_c8 = capacity;
    reference->buffer_capacity_c8 = capacity;
    recovered->flag_d0 = 0x5a;
    reference->flag_d0 = 0x5a;
    recovered->value_d4 = 0x5a5a5a5a;
    reference->value_d4 = 0x5a5a5a5a;

    for (unsigned i = 0; i < kBufferSize; ++i) pre_call_bytes[i] = recovered_bytes[i];

    recovered->reset(value);
    original_http_connection_reset(reference, value);

    for (unsigned i = 0; i < kBufferSize; ++i) {
        if (recovered_bytes[i] != reference_bytes[i]) return false;
    }
    if (recovered->buffer_cursor_c4 != begin) return false;
    if (recovered->flag_d0 != 1) return false;
    if (recovered->value_d4 != value) return false;
    if (recovered->state_64 != 0) return false;
    for (unsigned i = 0; i < kBufferSize; ++i) {
        if (!byte_is_written(i) && recovered_bytes[i] != pre_call_bytes[i]) return false;
    }
    return true;
}

extern "C" int test_main() {
    // Zero-everything and all-ones edges.
    if (!run_case(0u, 0u, 0u, 0u, 0u, 0u, 0u, 1u)) return 1;
    if (!run_case(0xffffffffu, 0u, 0u, 0u, 0u, 0u, 0u, 2u)) return 2;

    // Representative begin/cursor/capacity/value combinations, including
    // equal begin/cursor, cursor past begin, high-bit values and wrap edges.
    const uint32_t words[] = {
        0u, 1u, 0x7fffffffu, 0x80000000u, 0xffffffffu,
        0x12345678u, 0xdeadbeefu, 0x0000ffffu
    };
    unsigned code = 3u;
    for (unsigned i = 0; i < sizeof(words) / sizeof(words[0]); ++i) {
        for (unsigned j = 0; j < sizeof(words) / sizeof(words[0]); ++j) {
            const uint32_t value = words[(i + j) & 7u];
            const uint32_t begin = words[i];
            const uint32_t cursor = words[j];
            const uint32_t capacity = words[(i * 3u + j) & 7u];
            const uint8_t flag = static_cast<uint8_t>(words[i] & 0xffu);
            if (!run_case(value, begin, cursor, capacity, flag, words[j],
                          words[(i + 2u * j) & 7u], code)) {
                return static_cast<int>(code);
            }
            ++code;
        }
    }

    // Uniform backing: proves only the four fields are modified (no encoded
    // writes into padding or neighbours) and that +0xd0 is a single byte.
    if (!run_uniform_case(0u, 0x11111111u, 0x22222222u)) return 1000;
    if (!run_uniform_case(0xa5a5a5a5u, 0xffffffffu, 0x80000000u)) return 1001;
    if (!run_uniform_case(0xffffffffu, 0u, 0u)) return 1002;

    // Deterministic randomized fields and values.
    uint32_t state = 0x9e3779b9u;
    for (unsigned i = 0; i < 512; ++i) {
        const uint32_t value = next_word(&state);
        const uint32_t begin = next_word(&state);
        const uint32_t cursor = next_word(&state);
        const uint32_t capacity = next_word(&state);
        const uint32_t previous = next_word(&state);
        const uint32_t old_state = next_word(&state);
        const uint8_t flag = static_cast<uint8_t>(next_word(&state) >> 24);
        if (!run_case(value, begin, cursor, capacity, flag, previous,
                      old_state, i + 2000u)) {
            return 2000 + static_cast<int>(i);
        }
    }

    static const char message[] =
        "http-connection-reset: all comparisons passed\n";
    test_write(message, sizeof(message) - 1);
    return 0;
}
