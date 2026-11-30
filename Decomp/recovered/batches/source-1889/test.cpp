#include "impl.hpp"
#include <stdarg.h>
#include <stdint.h>

extern "C" int original_narrow_format_variadic(char*, size_t, const char*, ...);
extern "C" int test_install_fs(void*);
extern "C" unsigned test_get_fs_head();

// Exactly the audited shared import region, with only two slots bound.
extern "C" {
__attribute__((section(".shared_iat"), used, aligned(4))) unsigned char shared_iat[4096] = {};
}
struct Log {
    int calls;
    int order[2];
    char* destination;
    size_t size;
    size_t count;
    const char* format[2];
    unsigned args[2][3];
};
static Log log_state;
static int write_result, length_result;
static int writes;
static const unsigned fs_head = 0x13579bdfu;
static unsigned fs_storage[16];

static void record_args(int index, va_list arguments)
{
    // Callback reads a private cursor, like the 32-bit Windows CRT; this
    // makes a second traversal observable without consuming the caller's list.
    va_list cursor;
    va_copy(cursor, arguments);
    for (int i = 0; i < 3; ++i) log_state.args[index][i] = va_arg(cursor, unsigned);
    va_end(cursor);
}
extern "C" int recovered_vsnprintf_s(char* dest, size_t size, size_t count,
                                      const char* format, va_list args)
{
    int index = log_state.calls++;
    log_state.order[index] = 1;
    log_state.destination = dest;
    log_state.size = size;
    log_state.count = count;
    log_state.format[index] = format;
    record_args(index, args);
    if (writes && dest && size) {
        dest[0] = 'X';
        if (size > 1) dest[1] = 0;
    }
    return write_result;
}
extern "C" int recovered_vscprintf(const char* format, va_list args)
{
    int index = log_state.calls++;
    log_state.order[index] = 2;
    log_state.format[index] = format;
    record_args(index, args);
    return length_result;
}
static void reset_log()
{
    unsigned char* p = reinterpret_cast<unsigned char*>(&log_state);
    for (unsigned i = 0; i < sizeof(log_state); ++i) p[i] = 0;
}
static int same_log(const Log& a, const Log& b, char* dest_a, char* dest_b)
{
    if (a.calls != b.calls || a.destination != (b.destination ? dest_a : 0) ||
        b.destination != (a.destination ? dest_b : 0) || a.size != b.size || a.count != b.count) return 0;
    for (int i = 0; i < 2; ++i) {
        if (a.order[i] != b.order[i] || a.format[i] != b.format[i]) return 0;
        for (int j = 0; j < 3; ++j) if (a.args[i][j] != b.args[i][j]) return 0;
    }
    return 1;
}
static void set_slot(unsigned offset, void (*callback)())
{
    *reinterpret_cast<void (**)()>(shared_iat + offset) = callback;
}
extern "C" int test_main()
{
    fs_storage[0] = fs_head;
    if (test_install_fs(fs_storage) != 0 || test_get_fs_head() != fs_head) return 1;
    set_slot(0x3bc, reinterpret_cast<void (*)()>(recovered_vsnprintf_s));
    set_slot(0x3a8, reinterpret_cast<void (*)()>(recovered_vscprintf));
    static const char format[] = "controlled %u %u %u";
    static const size_t sizes[] = {0, 1, 2, 8, 0xffffffffu};
    static const int results[] = {-1, -2, 0, 1, 127};
    static const int lengths[] = {-1, -2, 0, 35};
    for (unsigned s = 0; s < sizeof(sizes)/sizeof(sizes[0]); ++s)
      for (unsigned w = 0; w < sizeof(results)/sizeof(results[0]); ++w)
       for (unsigned l = 0; l < sizeof(lengths)/sizeof(lengths[0]); ++l)
        for (int mode = 0; mode < 3; ++mode) {
            char original_buffer[12], recovered_buffer[12];
            for (int i = 0; i < 12; ++i) original_buffer[i] = recovered_buffer[i] = static_cast<char>(0x40 + i);
            char* od = mode == 0 ? 0 : original_buffer + 2;
            char* rd = mode == 0 ? 0 : recovered_buffer + 2;
            write_result = results[w]; length_result = lengths[l]; writes = mode == 2;
            reset_log();
            int actual = original_narrow_format_variadic(od, sizes[s], format, 0x11223344u, 0x89abcdefu, 0u);
            if (test_get_fs_head() != fs_head) return 2;
            Log original_log = log_state;
            reset_log();
            int recovered = narrow_format_variadic(rd, sizes[s], format, 0x11223344u, 0x89abcdefu, 0u);
            if (actual != recovered || !same_log(original_log, log_state, od, rd)) return 3;
            for (int i = 0; i < 12; ++i) if (original_buffer[i] != recovered_buffer[i]) return 4;
            int expected_calls = sizes[s] == 0 ? 1 : (write_result == -1 ? 2 : 1);
            if (original_log.calls != expected_calls || original_log.order[0] != (sizes[s] ? 1 : 2)) return 5;
            if (expected_calls == 2 && original_log.order[1] != 2) return 6;
            if (actual != (sizes[s] && write_result != -1 ? write_result : length_result)) return 7;
            for (int i = 0; i < expected_calls; ++i) {
                if (original_log.format[i] != format || original_log.args[i][0] != 0x11223344u ||
                    original_log.args[i][1] != 0x89abcdefu || original_log.args[i][2] != 0u) return 8;
            }
            if (sizes[s] && (original_log.destination != od || original_log.size != sizes[s] || original_log.count != 0xffffffffu)) return 9;
        }
    return 0;
}
