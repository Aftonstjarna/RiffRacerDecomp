#include "impl.hpp"

using riff_recovered::ResourcePairVector;

// GCC i386 thiscall free-function binding to the accepted reference assembly.
extern "C" void __attribute__((thiscall))
original_resource_pair_vector_ensure_spare(ResourcePairVector*, uint32_t);

extern "C" int test_install_fs(void* writable_storage);
extern "C" unsigned test_get_fs_head();

namespace {

const uint32_t kMaxSize = 0x1fffffffu;

uint32_t fs_storage[8];
unsigned fs_head_value = 0;

unsigned reallocate_calls = 0;
unsigned error_calls = 0;
uint32_t last_capacity = 0;
ResourcePairVector* last_receiver = 0;

// Exact x86 SAR reg,3 used independently to classify and check cases.
uint32_t test_sar3(uint32_t value) {
    const uint32_t shifted = value >> 3;
    return (value & 0x80000000u) ? (shifted | 0xe0000000u) : shifted;
}

struct GuardedVector {
    uint32_t before;
    ResourcePairVector vector;
    uint32_t after;
};

// Compare paths that must return without touching the reallocation or error
// dependencies.  The original assembly has no other side effects on this path.
int compare_no_growth(uint32_t begin, uint32_t end, uint32_t limit,
                      uint32_t count) {
    GuardedVector recovered = {0x11223344u, {begin, end, limit}, 0xaabbccddu};
    GuardedVector original = recovered;

    reallocate_calls = 0;
    error_calls = 0;
    last_capacity = 0;
    last_receiver = 0;

    recovered.vector.ensure_spare(count);
    if (reallocate_calls != 0 || error_calls != 0) return 1;

    original_resource_pair_vector_ensure_spare(&original.vector, count);
    if (test_get_fs_head() != fs_head_value) return 2;

    if (recovered.before != 0x11223344u || recovered.after != 0xaabbccddu ||
        original.before != 0x11223344u || original.after != 0xaabbccddu) {
        return 3;
    }
    if (recovered.vector.begin != begin || recovered.vector.end != end ||
        recovered.vector.capacity_end != limit) {
        return 4;
    }
    if (original.vector.begin != begin || original.vector.end != end ||
        original.vector.capacity_end != limit) {
        return 5;
    }
    if (recovered.vector.begin != original.vector.begin ||
        recovered.vector.end != original.vector.end ||
        recovered.vector.capacity_end != original.vector.capacity_end) {
        return 6;
    }
    return 0;
}

// Check a call that may enter the growth path.  The original tail-jumps into
// the external reallocator at 0x41c5e0 and can call the non-returning
// length-error import at 0x92d168, so the request is checked against an
// independent expected-state calculation and the recovered member's spies.
int check_growth(uint32_t begin, uint32_t end, uint32_t limit,
                 uint32_t count) {
    const uint32_t spare = test_sar3(limit - end);
    const bool grows = spare < count;

    unsigned expected_errors = 0;
    uint32_t expected_capacity = 0;
    if (grows) {
        const uint32_t size = test_sar3(end - begin);
        if (kMaxSize - size < count) expected_errors = 1;
        const uint32_t required = size + count;
        const uint32_t capacity = test_sar3(limit - begin);
        const uint32_t half = capacity >> 1;
        expected_capacity =
            (kMaxSize - half < capacity) ? 0u : capacity + half;
        if (expected_capacity < required) expected_capacity = required;
    }

    GuardedVector value = {0x55667788u, {begin, end, limit}, 0x99aabbccu};
    reallocate_calls = 0;
    error_calls = 0;
    last_capacity = 0xdeadbeefu;
    last_receiver = 0;

    value.vector.ensure_spare(count);
    if (test_get_fs_head() != fs_head_value) return 1;

    if (grows) {
        if (reallocate_calls != 1 || error_calls != expected_errors) return 2;
        if (last_capacity != expected_capacity) return 3;
        if (last_receiver != &value.vector) return 4;
    } else {
        if (reallocate_calls != 0 || error_calls != 0) return 5;
    }

    if (value.before != 0x55667788u || value.after != 0x99aabbccu) return 6;
    if (value.vector.begin != begin || value.vector.end != end ||
        value.vector.capacity_end != limit) {
        return 7;
    }
    return 0;
}

}  // namespace

// Minimal freestanding test support.  No 32-bit C runtime is linked, and the
// compiler may lower aggregate copies or zeroing to these routines.
extern "C" void* memcpy(void* destination, const void* source, unsigned count) {
    unsigned char* dst = static_cast<unsigned char*>(destination);
    const unsigned char* src = static_cast<const unsigned char*>(source);
    for (unsigned i = 0; i < count; ++i) dst[i] = src[i];
    return destination;
}

extern "C" void* memset(void* destination, int value, unsigned count) {
    unsigned char* dst = static_cast<unsigned char*>(destination);
    for (unsigned i = 0; i < count; ++i) dst[i] = static_cast<unsigned char>(value);
    return destination;
}

// The original calls this through IAT slot 0x92d168 with the fixed message at
// 0x999938.  The real import does not return; this controlled hook returns so
// the arithmetic after a misplaced call can be observed.
extern "C" void riff_recovered_resource_pair_length_error(const char* message) {
    ++error_calls;
    const char expected[] = "vector<T> too long";
    for (unsigned i = 0; i < sizeof(expected); ++i) {
        if (message[i] != expected[i]) {
            error_calls += 100;
            break;
        }
    }
}

// Replacement for the external thiscall tail target at 0x41c5e0.
void RIFF_RECOVERED_THISCALL ResourcePairVector::reallocate(uint32_t capacity) {
    ++reallocate_calls;
    last_capacity = capacity;
    last_receiver = this;
}

extern "C" int test_main() {
    fs_storage[0] = 0x13579bdfu;
    if (test_install_fs(fs_storage) != 0) return 1;
    fs_head_value = test_get_fs_head();
    if (fs_head_value != fs_storage[0]) return 2;

    // Valid small vectors: every size, spare capacity and count up to the
    // spare count.  Count == spare checks the unsigned return boundary.
    for (uint32_t size = 0; size <= 16; ++size) {
        for (uint32_t spare = 0; spare <= 16; ++spare) {
            const uint32_t begin = 0x1000u;
            const uint32_t end = begin + size * 8u;
            const uint32_t limit = end + spare * 8u;
            for (uint32_t count = 0; count <= spare; ++count) {
                const int result =
                    compare_no_growth(begin, end, limit, count);
                if (result != 0) return 10 + result;
            }
        }
    }

    // Wrapped and malformed 32-bit headers.  The first check is the only gate
    // on the original return path, so count <= unsigned spare is safe.
    const uint32_t bases[] = {
        0u, 1u, 0x1000u, 0x7ffffff0u, 0x80000000u, 0xfffffff0u, 0xfffffff8u
    };
    const uint32_t deltas[] = {
        0u, 1u, 7u, 8u, 9u, 0x7ffffff8u, 0x80000000u, 0x80000008u,
        0xfffffff8u, 0xffffffffu
    };
    for (unsigned bi = 0; bi < sizeof(bases) / sizeof(bases[0]); ++bi) {
        for (unsigned de = 0; de < sizeof(deltas) / sizeof(deltas[0]); ++de) {
            const uint32_t end = bases[bi] + deltas[de];
            for (unsigned dl = 0; dl < sizeof(deltas) / sizeof(deltas[0]); ++dl) {
                const uint32_t limit = bases[bi] + deltas[dl];
                const uint32_t spare = test_sar3(limit - end);
                const uint32_t counts[] = {
                    0u, 1u, spare, spare ? spare - 1u : 0u,
                    0x80000000u, 0xffffffffu
                };
                for (unsigned ci = 0; ci < sizeof(counts) / sizeof(counts[0]); ++ci) {
                    if (counts[ci] > spare) continue;
                    const int result =
                        compare_no_growth(bases[bi], end, limit, counts[ci]);
                    if (result != 0) return 40 + result;
                }
            }
        }
    }

    // Deterministic random no-growth and growth/error cases.
    uint32_t random = 0x92e13807u;
    for (unsigned i = 0; i < 5000; ++i) {
        random = random * 1664525u + 1013904223u;
        const uint32_t begin = random;
        random = random * 1664525u + 1013904223u;
        const uint32_t end = random;
        random = random * 1664525u + 1013904223u;
        const uint32_t limit = random;
        random = random * 1664525u + 1013904223u;
        const uint32_t count = random;

        const uint32_t spare = test_sar3(limit - end);
        const uint32_t safe_count = (count <= spare) ? count : spare;
        int result = compare_no_growth(begin, end, limit, safe_count);
        if (result != 0) return 70 + result;

        result = check_growth(begin, end, limit, count);
        if (result != 0) return 80 + result;
    }

    // Hand-checked growth, maximum-size, negative-capacity wrap and error
    // boundaries.  Expected capacities are recorded explicitly.
    struct GrowthCase {
        uint32_t begin, end, limit, count, capacity;
        unsigned errors;
    };
    const GrowthCase cases[] = {
        {0x1000u, 0x1000u, 0x1000u, 0x1u, 0x1u, 0u},
        {0x1000u, 0x1008u, 0x1010u, 0x2u, 0x3u, 0u},
        {0x1000u, 0x1050u, 0x1050u, 0x1u, 0xfu, 0u},
        {0x1000u, 0x1050u, 0x1050u, 0xc8u, 0xd2u, 0u},
        {0x1000u, 0x1050u, 0x1050u, 0x1ffffff5u, 0x1fffffffu, 0u},
        {0x1000u, 0x1050u, 0x1050u, 0x1ffffff6u, 0x20000000u, 1u},
        {0x0u, 0x0u, 0x0u, 0x20000000u, 0x20000000u, 1u},
        {0x0u, 0x0u, 0x0u, 0xffffffffu, 0xffffffffu, 1u},
        {0x2000u, 0x1000u, 0x1000u, 0x1u, 0xfffffe01u, 0u},
        {0x2000u, 0x1000u, 0x1000u, 0x20000002u, 0x1ffffe02u, 0u},
        {0x8u, 0x0u, 0x0u, 0x1u, 0x0u, 0u},
        {0x1000u, 0x0u, 0x0u, 0x1u, 0xfffffe01u, 0u},
        {0x0u, 0x7ffffff8u, 0x7ffffff8u, 0x1u, 0x17fffffeu, 0u},
        {0x0u, 0x7ffffff8u, 0x7ffffff8u, 0x10000000u, 0x1fffffffu, 0u},
        {0x0u, 0x7ffffff8u, 0x7ffffff8u, 0x10000001u, 0x20000000u, 1u},
        {0x0u, 0x7ffffff8u, 0x7ffffff8u, 0xffffffffu, 0x17fffffeu, 1u}
    };
    for (unsigned i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        const GrowthCase& c = cases[i];
        GuardedVector value =
            {0x0badf00du, {c.begin, c.end, c.limit}, 0xf00dbaadu};
        reallocate_calls = 0;
        error_calls = 0;
        last_capacity = 0;
        last_receiver = 0;
        value.vector.ensure_spare(c.count);
        if (test_get_fs_head() != fs_head_value) return 100;
        if (reallocate_calls != 1 || last_capacity != c.capacity) return 101;
        if (last_receiver != &value.vector) return 102;
        if (error_calls != c.errors) return 103;
        if (value.before != 0x0badf00du || value.after != 0xf00dbaadu) {
            return 104;
        }
        if (value.vector.begin != c.begin || value.vector.end != c.end ||
            value.vector.capacity_end != c.limit) {
            return 105;
        }
    }

    if (test_get_fs_head() != fs_head_value) return 110;
    return 0;
}
