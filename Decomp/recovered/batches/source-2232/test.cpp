#include "impl.hpp"
#include <stddef.h>
#include <stdint.h>

using rr::recovered::audio::AudioDecoder;
using rr::recovered::audio::DecodeFormatState;

// Accepted reference entry point at original VA 0x55cff0.  Native x86 thiscall
// keeps ECX=this, exactly like the original method.
extern "C" int __attribute__((thiscall))
original_decode_format_state_reset_55cff0(AudioDecoder* decoder);
extern "C" int test_install_fs(void* writable_storage);
extern "C" unsigned test_get_fs_head();

// Audited shared IAT backing at 0x92d000 (exact 4096 bytes).  Slots used here:
// +0x38c fprintf, +0x390 __iob_func, +0x484 memset (via thunk 0x8f8d7e).
extern "C" {
unsigned char shared_iat[4096]
    __attribute__((section(".shared_iat"), used, aligned(4))) = {};
}

static unsigned char iob_storage[0x80];
static unsigned char *mutation_target;
static int fill_tracking;

static int iob_calls;
static int print_calls;
static int fill_calls;
static void *print_stream;
static const char *print_format;
static void *fill_destination;
static int fill_value;
static size_t fill_count;

extern "C" void *RR_CDECL rr_decode_iob_func(void) {
    ++iob_calls;
    return iob_storage;
}

extern "C" int RR_CDECL rr_decode_fprintf(void *stream, const char *format, ...) {
    ++print_calls;
    print_stream = stream;
    print_format = format;
    // Prove the clear happens after the diagnostic: this marker is written
    // inside the 0xf0-byte table and must be zeroed by the following memset.
    if (mutation_target != 0) *mutation_target = 0xa5;
    return 0x1234;
}

extern "C" void *RR_CDECL memset(void *destination, int value, size_t count) {
    if (fill_tracking) {
        ++fill_calls;
        fill_destination = destination;
        fill_value = value;
        fill_count = count;
    }
    unsigned char *d = static_cast<unsigned char *>(destination);
    for (size_t i = 0; i < count; ++i) d[i] = static_cast<unsigned char>(value);
    return destination;
}

extern "C" void *RR_CDECL memcpy(void *destination, const void *source, size_t count) {
    unsigned char *d = static_cast<unsigned char *>(destination);
    const unsigned char *s = static_cast<const unsigned char *>(source);
    for (size_t i = 0; i < count; ++i) d[i] = s[i];
    return destination;
}

namespace {

struct GuardedDecoder {
    uint32_t head_guard;
    AudioDecoder decoder;
    uint32_t tail_guard;
};

static_assert(sizeof(DecodeFormatState) == 0x110, "format state size");
static_assert(offsetof(DecodeFormatState, format_id) == 0x00, "format id offset");
static_assert(offsetof(DecodeFormatState, flags) == 0x04, "flags offset");
static_assert(offsetof(DecodeFormatState, format_table) == 0x20, "table offset");
static_assert(sizeof(((DecodeFormatState *)0)->format_table) == 0xf0, "table size");
static_assert(offsetof(AudioDecoder, format_state) == 0x6da8, "state offset");
static_assert(offsetof(AudioDecoder, last_error) == 0x6ed8, "status offset");
static_assert(sizeof(AudioDecoder) == 0x6edc, "decoder size");
static_assert(offsetof(GuardedDecoder, decoder) == 4, "guard offset");

static GuardedDecoder original_block;
static GuardedDecoder recovered_block;
static unsigned char initial_block[sizeof(GuardedDecoder)];
static uint32_t fs_storage[16];
static unsigned expected_fs_head;

static const uintptr_t kOriginalMessageAddress = 0xa00700u;
static const char kExpectedMessage[] = "Note: Disabling all formats.\n";

struct CallLog {
    int iob;
    int prints;
    int fills;
    void *stream;
    const char *format;
    void *destination;
    int value;
    size_t count;
};

static void zero_log(CallLog *log) {
    log->iob = 0;
    log->prints = 0;
    log->fills = 0;
    log->stream = 0;
    log->format = 0;
    log->destination = 0;
    log->value = -1;
    log->count = 0;
}

static void reset_log() {
    iob_calls = 0;
    print_calls = 0;
    fill_calls = 0;
    print_stream = 0;
    print_format = 0;
    fill_destination = 0;
    fill_value = -1;
    fill_count = 0;
}

static CallLog capture_log() {
    CallLog log;
    log.iob = iob_calls;
    log.prints = print_calls;
    log.fills = fill_calls;
    log.stream = print_stream;
    log.format = print_format;
    log.destination = fill_destination;
    log.value = fill_value;
    log.count = fill_count;
    return log;
}

static void accumulate_log(CallLog *total, const CallLog &log) {
    total->iob += log.iob;
    total->prints += log.prints;
    total->fills += log.fills;
    total->stream = log.stream;
    total->format = log.format;
    total->destination = log.destination;
    total->value = log.value;
    total->count = log.count;
}

static void fill_pattern(unsigned char *bytes, size_t size, unsigned seed) {
    for (size_t i = 0; i < size; ++i) {
        bytes[i] = static_cast<unsigned char>((i * 37u + seed * 101u + (i >> 8) * 13u) & 0xffu);
    }
}

static void copy_bytes(void *destination, const void *source, size_t size) {
    unsigned char *d = static_cast<unsigned char *>(destination);
    const unsigned char *s = static_cast<const unsigned char *>(source);
    for (size_t i = 0; i < size; ++i) d[i] = s[i];
}

static void put_pointer(unsigned offset, void *value) {
    const uint32_t address = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(value));
    for (unsigned i = 0; i < 4; ++i) {
        shared_iat[offset + i] = static_cast<unsigned char>(address >> (i * 8));
    }
}

static bool text_matches_original_note(const char *text) {
    if (text == 0) return false;
    if (reinterpret_cast<uintptr_t>(text) == kOriginalMessageAddress) return true;
    for (size_t i = 0; i < sizeof(kExpectedMessage); ++i) {
        if (text[i] != kExpectedMessage[i]) return false;
    }
    return true;
}

static int check_log(const CallLog &log, AudioDecoder *decoder, bool should_print) {
    const unsigned expected_dispatches = should_print ? 1u : 0u;
    if (log.iob != static_cast<int>(expected_dispatches)) return 1;
    if (log.prints != static_cast<int>(expected_dispatches)) return 2;
    if (log.fills != 1) return 3;
    if (log.destination != decoder->format_state.format_table) return 4;
    if (log.value != 0) return 5;
    if (log.count != 0xf0u) return 6;
    if (should_print) {
        if (log.stream != iob_storage + 0x40) return 7;
    } else {
        if (log.stream != 0 || log.format != 0) return 8;
    }
    return 0;
}

static int run_case(int32_t format_id, uint32_t flags, unsigned seed, int passes) {
    fill_pattern(reinterpret_cast<unsigned char *>(&original_block),
                 sizeof(original_block), seed);
    original_block.decoder.format_state.format_id = format_id;
    original_block.decoder.format_state.flags = flags;
    copy_bytes(&recovered_block, &original_block, sizeof(original_block));
    copy_bytes(initial_block, &original_block, sizeof(original_block));

    const bool should_print = (format_id >= 3) && ((flags & 0x20u) == 0u);
    CallLog original_total;
    CallLog recovered_total;
    zero_log(&original_total);
    zero_log(&recovered_total);

    // Oracle call(s).
    for (int pass = 0; pass < passes; ++pass) {
        reset_log();
        fill_tracking = 1;
        mutation_target = original_block.decoder.format_state.format_table;
        const int result =
            original_decode_format_state_reset_55cff0(&original_block.decoder);
        fill_tracking = 0;
        mutation_target = 0;
        if (result != 0) return 10;
        if (test_get_fs_head() != expected_fs_head) return 11;
        CallLog log = capture_log();
        int check = check_log(log, &original_block.decoder, should_print);
        if (check != 0) return 20 + check;
        if (should_print) {
            if (log.format != reinterpret_cast<const char *>(kOriginalMessageAddress)) return 30;
        }
        accumulate_log(&original_total, log);
    }

    // Recovered call(s) from the same initial bytes.
    copy_bytes(&recovered_block, initial_block, sizeof(initial_block));
    for (int pass = 0; pass < passes; ++pass) {
        reset_log();
        fill_tracking = 1;
        mutation_target = recovered_block.decoder.format_state.format_table;
        const int result = recovered_block.decoder.reset_format_state();
        fill_tracking = 0;
        mutation_target = 0;
        if (result != 0) return 40;
        if (test_get_fs_head() != expected_fs_head) return 41;
        CallLog log = capture_log();
        int check = check_log(log, &recovered_block.decoder, should_print);
        if (check != 0) return 50 + check;
        if (should_print) {
            if (!text_matches_original_note(log.format)) return 60;
        }
        accumulate_log(&recovered_total, log);
    }

    if (original_total.iob != recovered_total.iob) return 70;
    if (original_total.prints != recovered_total.prints) return 71;
    if (original_total.fills != recovered_total.fills) return 72;
    if (original_total.stream != recovered_total.stream) return 73;
    // Destinations differ because the two calls use different object copies;
    // check_log already verified each call's destination against its own table.
    if (original_total.value != recovered_total.value) return 75;
    if (original_total.count != recovered_total.count) return 76;

    // Whole-object comparison including untouched gaps and both guards.
    const unsigned char *a = reinterpret_cast<const unsigned char *>(&original_block);
    const unsigned char *b = reinterpret_cast<const unsigned char *>(&recovered_block);
    for (size_t i = 0; i < sizeof(original_block); ++i) {
        if (a[i] != b[i]) return 80;
    }

    // Expected transformation: only the 0xf0-byte format table becomes zero.
    const size_t decoder_offset = offsetof(GuardedDecoder, decoder);
    const size_t table_offset = decoder_offset + offsetof(AudioDecoder, format_state) +
                                offsetof(DecodeFormatState, format_table);
    const size_t table_end = table_offset + 0xf0u;
    for (size_t i = 0; i < sizeof(original_block); ++i) {
        const unsigned char expected =
            (i >= table_offset && i < table_end) ? 0u : initial_block[i];
        if (a[i] != expected) return 90;
    }
    return 0;
}

} // namespace

extern "C" int test_main() {
    fs_storage[0] = 0xffffffffu;
    if (test_install_fs(fs_storage) != 0) return 5;
    expected_fs_head = test_get_fs_head();
    if (expected_fs_head != 0xffffffffu) return 6;

    put_pointer(0x38c, reinterpret_cast<void *>(&rr_decode_fprintf));
    put_pointer(0x390, reinterpret_cast<void *>(&rr_decode_iob_func));
    put_pointer(0x484, reinterpret_cast<void *>(&memset));

    // Null ECX: original returns -1 before reading or writing anything.
    reset_log();
    fill_tracking = 1;
    if (original_decode_format_state_reset_55cff0(0) != -1) return 1;
    fill_tracking = 0;
    if (test_get_fs_head() != expected_fs_head) return 7;
    if (iob_calls != 0 || print_calls != 0 || fill_calls != 0) return 2;
    reset_log();
    fill_tracking = 1;
    if (rr::recovered::audio::reset_format_state(0) != -1) return 3;
    fill_tracking = 0;
    if (iob_calls != 0 || print_calls != 0 || fill_calls != 0) return 4;

    struct Case {
        int32_t format_id;
        uint32_t flags;
        unsigned seed;
        int passes;
    };
    // Signed format threshold, the low-byte-only quiet bit, and repeated calls.
    const Case cases[] = {
        {0, 0x00000000u, 1u, 1},
        {1, 0x00000000u, 2u, 1},
        {2, 0x00000000u, 3u, 1},
        {3, 0x00000000u, 4u, 1},
        {4, 0x00000000u, 5u, 1},
        {3, 0x00000020u, 6u, 1},
        {4, 0x00000020u, 7u, 1},
        {4, 0x00000100u, 8u, 1},
        {4, 0x00000120u, 9u, 1},
        {3, 0xffffffffu, 10u, 1},
        {-1, 0x00000000u, 11u, 1},
        {(-2147483647 - 1), 0x00000000u, 12u, 1},
        {2147483647, 0x00000000u, 13u, 1},
        {3, 0x5a5a5a5au, 14u, 1},
        {3, 0xffffffdfu, 15u, 1},
        {3, 0x20ffffffu, 16u, 1},
        {3, 0x01000000u, 17u, 1},
        {4, 0x00000000u, 18u, 2},
        {3, 0x00000000u, 19u, 3},
        {3, 0x00000020u, 20u, 2},
    };

    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        const int result = run_case(cases[i].format_id, cases[i].flags,
                                    cases[i].seed, cases[i].passes);
        if (result != 0) return 100 + static_cast<int>(i) * 3 + result;
    }
    return 0;
}
