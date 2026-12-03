#include "impl.hpp"
#include <stddef.h>

// Test-only placement new; this freestanding harness has no C++ runtime.
void* operator new(size_t, void* storage) { return storage; }

extern "C" void test_write(const char*, unsigned);

// Original routine at VA 0x56c910.  A constructor uses thiscall (ECX = this)
// and the original returns this in EAX.  The accepted oracle assembly is
// linked at the original virtual address by the trusted harness.
extern "C" rr::recovered::wsNetworkCloudStorage*
__attribute__((thiscall)) original_network_message_construct(
    rr::recovered::wsNetworkCloudStorage*);

namespace {

using rr::recovered::wsNetworkCloudStorage;

struct Guarded {
    unsigned char before[16];
    wsNetworkCloudStorage object;
    unsigned char after[16];
};

static_assert(sizeof(Guarded) == 0x60, "guard layout");

unsigned char initial_bytes[sizeof(Guarded)] __attribute__((aligned(16)));
unsigned char reference_bytes[sizeof(Guarded)] __attribute__((aligned(16)));
unsigned char candidate_bytes[sizeof(Guarded)] __attribute__((aligned(16)));
unsigned char expected_bytes[sizeof(Guarded)] __attribute__((aligned(16)));

void copy_bytes(void* destination, const void* source, unsigned count) {
    unsigned char* d = static_cast<unsigned char*>(destination);
    const unsigned char* s = static_cast<const unsigned char*>(source);
    for (unsigned i = 0; i < count; ++i) d[i] = s[i];
}

bool equal_bytes(const void* first, const void* second, unsigned count) {
    const unsigned char* a = static_cast<const unsigned char*>(first);
    const unsigned char* b = static_cast<const unsigned char*>(second);
    for (unsigned i = 0; i < count; ++i)
        if (a[i] != b[i]) return false;
    return true;
}

void store_u32(unsigned char* address, unsigned offset, uint32_t value) {
    for (unsigned i = 0; i < 4; ++i)
        address[offset + i] = static_cast<unsigned char>(value >> (8 * i));
}

void fill_initial(unsigned seed) {
    for (unsigned i = 0; i < sizeof(initial_bytes); ++i) {
        unsigned v = (i * 73u + seed * 151u) ^ (i >> 1);
        initial_bytes[i] = static_cast<unsigned char>(v);
    }
}

// Expected final object bytes, including untouched gaps.  The object begins
// at offset 16 in Guarded.
void make_expected(unsigned object_offset) {
    copy_bytes(expected_bytes, initial_bytes, sizeof(expected_bytes));
    unsigned char* o = expected_bytes + object_offset;
    store_u32(o, 0x00, 0x00a00eb4u);
    store_u32(o, 0x04, 0x00a00ec8u);
    o[0x08] = 1;
    store_u32(o, 0x0c, 0x00a00ec0u);
    store_u32(o, 0x10, 0);
    store_u32(o, 0x14, 0);
    store_u32(o, 0x18, 0);
    store_u32(o, 0x1c, 0);
    store_u32(o, 0x20, 0);
    o[0x24] = 0;
    store_u32(o, 0x34, 0);
    store_u32(o, 0x38, 0x0000000fu);
    o[0x3c] = 0;
}

} // namespace

extern "C" int test_main() {
    const unsigned object_offset = 16;

    // Diverse pre-existing bytes: the constructor must preserve the +0x09
    // padding, inline-text tail, +0x3d padding, and both guard regions.
    for (unsigned seed = 0; seed < 64; ++seed) {
        fill_initial(seed);
        copy_bytes(reference_bytes, initial_bytes, sizeof(initial_bytes));
        copy_bytes(candidate_bytes, initial_bytes, sizeof(initial_bytes));
        make_expected(object_offset);

        Guarded* reference = reinterpret_cast<Guarded*>(reference_bytes);
        Guarded* candidate = reinterpret_cast<Guarded*>(candidate_bytes);

        wsNetworkCloudStorage* returned =
            original_network_message_construct(&reference->object);
        if (returned != &reference->object) return 1;

        new (static_cast<void*>(&candidate->object)) wsNetworkCloudStorage();

        // Direct differential check of the complete object and guard bytes.
        if (!equal_bytes(reference_bytes, candidate_bytes,
                         sizeof(reference_bytes))) return 2;
        // Independent assertion of every written field and untouched byte.
        if (!equal_bytes(candidate_bytes, expected_bytes,
                         sizeof(candidate_bytes))) return 3;
        // The reference must also match the independently derived layout.
        if (!equal_bytes(reference_bytes, expected_bytes,
                         sizeof(reference_bytes))) return 4;

        const unsigned char* original_object = reference_bytes + object_offset;
        const unsigned char* recovered_object = candidate_bytes + object_offset;
        if (!equal_bytes(original_object, recovered_object, 0x40)) return 5;
        if (!equal_bytes(reference_bytes, initial_bytes, 16)) return 6;
        if (!equal_bytes(reference_bytes + sizeof(reference_bytes) - 16,
                         initial_bytes + sizeof(initial_bytes) - 16, 16))
            return 7;
    }

    // Explicit patterns that exercise all-zero/all-one prefill and every byte
    // value in the untouched inline-text tail.
    const unsigned char all_zero[sizeof(Guarded)] = {0};
    const unsigned char all_one[sizeof(Guarded)] = {
        0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
        0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
        0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
        0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
        0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
        0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
        0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
        0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
        0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
        0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
        0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
        0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff};
    const unsigned char* patterns[2] = {all_zero, all_one};
    for (unsigned p = 0; p < 2; ++p) {
        copy_bytes(initial_bytes, patterns[p], sizeof(initial_bytes));
        copy_bytes(reference_bytes, initial_bytes, sizeof(initial_bytes));
        copy_bytes(candidate_bytes, initial_bytes, sizeof(initial_bytes));
        make_expected(object_offset);
        Guarded* reference = reinterpret_cast<Guarded*>(reference_bytes);
        Guarded* candidate = reinterpret_cast<Guarded*>(candidate_bytes);
        if (original_network_message_construct(&reference->object) !=
            &reference->object) return 8;
        new (static_cast<void*>(&candidate->object)) wsNetworkCloudStorage();
        if (!equal_bytes(reference_bytes, candidate_bytes,
                         sizeof(reference_bytes))) return 9;
        if (!equal_bytes(candidate_bytes, expected_bytes,
                         sizeof(candidate_bytes))) return 10;
    }

    const char message[] =
        "network-message-construct: 66 differential cases passed\n";
    test_write(message, sizeof(message) - 1);
    return 0;
}
