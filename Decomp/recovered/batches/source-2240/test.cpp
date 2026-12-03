// GCC behavioral harness for the recovered decode-worker name-buffer accessor.
// The original reference routine is the accepted assembly at VA 0x0055C910.
#include "impl.hpp"

#include <stddef.h>
#include <stdint.h>

using rr::recovered::AudioDecoder;

// GCC i386 binding for the original internal register convention:
// EAX=dummy, EDX=primary out, ECX=decoder, stack=metadata out (caller-cleaned).
// The dummy first parameter places the real arguments in the original
// registers without pretending this is C++ fastcall/thiscall.
extern "C" int32_t __attribute__((regparm(3)))
original_decode_worker_name_buffers(unsigned dummy, void** primary,
                                    AudioDecoder* self, void** metadata_out);

extern "C" void test_write(const char*, unsigned);

extern "C" void* memcpy(void* destination, const void* source, size_t count) {
    uint8_t* out = static_cast<uint8_t*>(destination);
    const uint8_t* in = static_cast<const uint8_t*>(source);
    for (size_t i = 0; i < count; ++i) out[i] = in[i];
    return destination;
}

extern "C" void* memset(void* destination, int value, size_t count) {
    uint8_t* out = static_cast<uint8_t*>(destination);
    for (size_t i = 0; i < count; ++i)
        out[i] = static_cast<uint8_t>(value);
    return destination;
}

namespace {

const uint32_t kSentinelPrimary = 0x11111111u;
const uint32_t kSentinelMetadata = 0x22222222u;

struct Guarded {
    uint32_t before[4];
    AudioDecoder decoder;
    uint32_t after[4];
};

Guarded reference_object;
Guarded recovered_object;
Guarded expected_object;
uint8_t initial_image[sizeof(Guarded)];

static_assert(offsetof(Guarded, decoder) == 16, "front guard");
static_assert(sizeof(Guarded) == 16 + 0x6FC8 + 16, "guarded extent");

// Controlled implementation of the un-recovered helper at VA 0x0058B720.
unsigned stub_calls;
AudioDecoder* stub_this;
uint32_t stub_state_before;
void* stub_primary_at_entry;
void* stub_metadata_at_entry;
uint32_t stub_new_state;
uint32_t stub_new_flags;
unsigned stub_mutate;
void** observed_primary;
void** observed_metadata;

uint8_t pattern_byte(unsigned index, unsigned mode) {
    if (mode == 0) return 0x00u;
    if (mode == 1) return 0xFFu;
    if (mode == 2) return 0x55u;
    if (mode == 3) return 0xAAu;
    uint32_t x = static_cast<uint32_t>(index) * 73u +
                 static_cast<uint32_t>(mode) * 131u + 0x9E3779B9u;
    x ^= x >> 13;
    x *= 0x85EBCA6Bu;
    x ^= x >> 16;
    return static_cast<uint8_t>(x >> 24);
}

void fill_case(Guarded& object, unsigned mode, uint32_t state, uint32_t flags) {
    uint8_t* bytes = reinterpret_cast<uint8_t*>(&object);
    for (size_t i = 0; i < sizeof(Guarded); ++i)
        bytes[i] = pattern_byte(static_cast<unsigned>(i), mode);
    object.decoder.metadata_state = state;
    object.decoder.stream_flags = flags;
}

bool bytes_equal(const void* first, const void* second, size_t count) {
    const uint8_t* a = static_cast<const uint8_t*>(first);
    const uint8_t* b = static_cast<const uint8_t*>(second);
    for (size_t i = 0; i < count; ++i)
        if (a[i] != b[i]) return false;
    return true;
}

void copy_bytes(void* destination, const void* source, size_t count) {
    uint8_t* out = static_cast<uint8_t*>(destination);
    const uint8_t* in = static_cast<const uint8_t*>(source);
    for (size_t i = 0; i < count; ++i) out[i] = in[i];
}

void reset_stub() {
    stub_calls = 0;
    stub_this = 0;
    stub_state_before = 0;
    stub_primary_at_entry = 0;
    stub_metadata_at_entry = 0;
    stub_new_state = 0;
    stub_new_flags = 0;
    stub_mutate = 0;
    observed_primary = 0;
    observed_metadata = 0;
}

int32_t call_original(void** primary, AudioDecoder* self, void** metadata_out) {
    return original_decode_worker_name_buffers(0u, primary, self, metadata_out);
}

// Direct oracle comparison for every branch that cannot enter the external
// helper 0x0058B720: null decoder and low state bits {0,0}.
int compare_safe(uint32_t state, uint32_t flags, bool null_self,
                 int out_mode, unsigned pattern) {
    fill_case(reference_object, pattern, state, flags);
    copy_bytes(initial_image, &reference_object, sizeof(Guarded));

    void* original_primary = reinterpret_cast<void*>(kSentinelPrimary);
    void* original_metadata = reinterpret_cast<void*>(kSentinelMetadata);
    void** original_primary_pointer = (out_mode & 1) ? &original_primary : 0;
    void** original_metadata_pointer = (out_mode & 2) ? &original_metadata : 0;

    reset_stub();
    const int32_t original_result = call_original(
        original_primary_pointer, null_self ? 0 : &reference_object.decoder,
        original_metadata_pointer);
    if (stub_calls != 0) return 1;

    fill_case(recovered_object, pattern, state, flags);
    void* recovered_primary = reinterpret_cast<void*>(kSentinelPrimary);
    void* recovered_metadata = reinterpret_cast<void*>(kSentinelMetadata);
    void** recovered_primary_pointer = (out_mode & 1) ? &recovered_primary : 0;
    void** recovered_metadata_pointer = (out_mode & 2) ? &recovered_metadata : 0;

    const int32_t recovered_result = rr::recovered::decode_worker_name_buffers(
        null_self ? 0 : &recovered_object.decoder,
        recovered_primary_pointer, recovered_metadata_pointer);
    if (stub_calls != 0) return 2;

    if (original_result != (null_self ? -1 : 0)) return 3;
    if (recovered_result != original_result) return 4;
    if (original_primary != recovered_primary ||
        original_metadata != recovered_metadata)
        return 5;
    if (out_mode & 1) {
        if (original_primary != 0 || recovered_primary != 0) return 6;
    } else {
        if (original_primary != reinterpret_cast<void*>(kSentinelPrimary) ||
            recovered_primary != reinterpret_cast<void*>(kSentinelPrimary))
            return 7;
    }
    if (out_mode & 2) {
        if (original_metadata != 0 || recovered_metadata != 0) return 8;
    } else {
        if (original_metadata != reinterpret_cast<void*>(kSentinelMetadata) ||
            recovered_metadata != reinterpret_cast<void*>(kSentinelMetadata))
            return 9;
    }
    if (!bytes_equal(&reference_object, &recovered_object, sizeof(Guarded)))
        return 10;
    if (!bytes_equal(&reference_object, initial_image, sizeof(Guarded)))
        return 11;
    return 0;
}

// Oracle-comparable aliasing cases: the out-parameter store can clear the very
// state byte that the routine reads afterwards.  The original zeroes outputs
// before testing the state, so such a call must skip the external helper.
int compare_state_alias(int out_mode, unsigned pattern) {
    fill_case(reference_object, pattern, 0xFFFFFF03u, 0xA5A5A5A5u);
    copy_bytes(initial_image, &reference_object, sizeof(Guarded));
    reset_stub();

    void** original_primary =
        (out_mode & 1) ? reinterpret_cast<void**>(&reference_object.decoder.metadata_state) : 0;
    void** original_metadata =
        (out_mode & 2) ? reinterpret_cast<void**>(&reference_object.decoder.metadata_state) : 0;
    const int32_t original_result = call_original(
        original_primary, &reference_object.decoder, original_metadata);
    if (stub_calls != 0) return 1;

    fill_case(recovered_object, pattern, 0xFFFFFF03u, 0xA5A5A5A5u);
    void** recovered_primary =
        (out_mode & 1) ? reinterpret_cast<void**>(&recovered_object.decoder.metadata_state) : 0;
    void** recovered_metadata =
        (out_mode & 2) ? reinterpret_cast<void**>(&recovered_object.decoder.metadata_state) : 0;
    const int32_t recovered_result = rr::recovered::decode_worker_name_buffers(
        &recovered_object.decoder, recovered_primary, recovered_metadata);
    if (stub_calls != 0) return 2;

    if (original_result != 0 || recovered_result != 0) return 3;
    if (!bytes_equal(&reference_object, &recovered_object, sizeof(Guarded)))
        return 4;
    if (reference_object.decoder.metadata_state != 0) return 5;
    if (recovered_object.decoder.metadata_state != 0) return 6;
    // Only the state dword is cleared; the flags word and guards stay put.
    if (reference_object.decoder.stream_flags != 0xA5A5A5A5u) return 7;
    if (recovered_object.decoder.stream_flags != 0xA5A5A5A5u) return 8;
    return 0;
}

// State low bits are already zero, so writing through an aliased flags pointer
// must not start metadata decoding.
int compare_flags_alias(int out_mode, unsigned pattern) {
    fill_case(reference_object, pattern, 0x00000100u, 0xFFFFFFFFu);
    reset_stub();
    void** original_primary =
        (out_mode & 1) ? reinterpret_cast<void**>(&reference_object.decoder.stream_flags) : 0;
    void** original_metadata =
        (out_mode & 2) ? reinterpret_cast<void**>(&reference_object.decoder.stream_flags) : 0;
    const int32_t original_result = call_original(
        original_primary, &reference_object.decoder, original_metadata);
    if (stub_calls != 0) return 1;

    fill_case(recovered_object, pattern, 0x00000100u, 0xFFFFFFFFu);
    void** recovered_primary =
        (out_mode & 1) ? reinterpret_cast<void**>(&recovered_object.decoder.stream_flags) : 0;
    void** recovered_metadata =
        (out_mode & 2) ? reinterpret_cast<void**>(&recovered_object.decoder.stream_flags) : 0;
    const int32_t recovered_result = rr::recovered::decode_worker_name_buffers(
        &recovered_object.decoder, recovered_primary, recovered_metadata);
    if (stub_calls != 0) return 2;

    if (original_result != 0 || recovered_result != 0) return 3;
    if (!bytes_equal(&reference_object, &recovered_object, sizeof(Guarded)))
        return 4;
    if (reference_object.decoder.metadata_state != 0x00000100u) return 5;
    if (recovered_object.decoder.metadata_state != 0x00000100u) return 6;
    if (out_mode & 1) {
        if (reference_object.decoder.stream_flags != 0) return 7;
    }
    return 0;
}

// A null decoder still clears outputs that happen to point into object
// storage, because the output stores precede the null test.
int compare_null_alias(unsigned pattern) {
    fill_case(reference_object, pattern, 0xFFFFFFFFu, 0xFFFFFFFFu);
    reset_stub();
    void** original_primary =
        reinterpret_cast<void**>(&reference_object.decoder.metadata_state);
    void** original_metadata =
        reinterpret_cast<void**>(&reference_object.decoder.stream_flags);
    const int32_t original_result = call_original(
        original_primary, 0, original_metadata);
    if (stub_calls != 0) return 1;

    fill_case(recovered_object, pattern, 0xFFFFFFFFu, 0xFFFFFFFFu);
    void** recovered_primary =
        reinterpret_cast<void**>(&recovered_object.decoder.metadata_state);
    void** recovered_metadata =
        reinterpret_cast<void**>(&recovered_object.decoder.stream_flags);
    const int32_t recovered_result = rr::recovered::decode_worker_name_buffers(
        0, recovered_primary, recovered_metadata);
    if (stub_calls != 0) return 2;

    if (original_result != -1 || recovered_result != -1) return 3;
    if (!bytes_equal(&reference_object, &recovered_object, sizeof(Guarded)))
        return 4;
    if (reference_object.decoder.metadata_state != 0) return 5;
    if (reference_object.decoder.stream_flags != 0) return 6;
    if (recovered_object.decoder.metadata_state != 0) return 7;
    if (recovered_object.decoder.stream_flags != 0) return 8;
    return 0;
}

// Non-null decoder with nonzero low state bits: the helper runs.  The helper
// call and all other dependencies are controlled here, so this path is checked
// against the original instruction semantics and explicit expected values
// rather than by executing the original through 0x0058B720.
int check_active(uint32_t state, uint32_t flags, int out_mode, unsigned mutate,
                 uint32_t new_state, uint32_t new_flags, unsigned pattern) {
    if ((state & 3u) == 0) return 1;
    fill_case(recovered_object, pattern, state, flags);
    copy_bytes(&expected_object, &recovered_object, sizeof(Guarded));
    copy_bytes(initial_image, &recovered_object, sizeof(Guarded));

    void* primary = reinterpret_cast<void*>(kSentinelPrimary);
    void* metadata = reinterpret_cast<void*>(kSentinelMetadata);
    void** primary_pointer = (out_mode & 1) ? &primary : 0;
    void** metadata_pointer = (out_mode & 2) ? &metadata : 0;

    reset_stub();
    stub_mutate = mutate;
    stub_new_state = new_state;
    stub_new_flags = new_flags;
    observed_primary = primary_pointer;
    observed_metadata = metadata_pointer;

    const int32_t result = rr::recovered::decode_worker_name_buffers(
        &recovered_object.decoder, primary_pointer, metadata_pointer);
    if (result != 0) return 2;
    if (stub_calls != 1) return 3;
    if (stub_this != &recovered_object.decoder) return 4;
    if (stub_state_before != state) return 5;

    // The two output pointers are cleared before the helper is entered.
    if (primary_pointer != 0) {
        if (stub_primary_at_entry != 0) return 6;
    } else {
        if (stub_primary_at_entry != reinterpret_cast<void*>(kSentinelPrimary))
            return 7;
    }
    if (metadata_pointer != 0) {
        if (stub_metadata_at_entry != 0) return 8;
    } else {
        if (stub_metadata_at_entry != reinterpret_cast<void*>(kSentinelMetadata))
            return 9;
    }

    const uint32_t flags_after = (mutate & 2u) ? new_flags : flags;
    const uint32_t state_before_update = (mutate & 1u) ? new_state : state;
    const uint32_t state_after =
        (state_before_update & 0xFFFFFFFEu) | 0x00000002u;

    expected_object.decoder.stream_flags = flags_after;
    expected_object.decoder.metadata_state = state_before_update;
    expected_object.decoder.metadata_state = state_after;

    if (primary_pointer != 0) {
        void* expected_primary = ((flags_after & 2u) != 0)
            ? static_cast<void*>(recovered_object.decoder.name_storage)
            : 0;
        if (primary != expected_primary) return 10;
    } else if (primary != reinterpret_cast<void*>(kSentinelPrimary)) {
        return 11;
    }
    if (metadata_pointer != 0) {
        void* expected_metadata =
            static_cast<void*>(recovered_object.decoder.metadata_structure);
        if (metadata != expected_metadata) return 12;
    } else if (metadata != reinterpret_cast<void*>(kSentinelMetadata)) {
        return 13;
    }

    if (recovered_object.decoder.metadata_state != state_after) return 14;
    if (!bytes_equal(&recovered_object, &expected_object, sizeof(Guarded)))
        return 15;
    // Guards remain exactly as initialized; the full expected image already
    // covers every other untouched byte.
    if (!bytes_equal(recovered_object.before, initial_image,
                     sizeof(recovered_object.before)))
        return 16;
    if (!bytes_equal(recovered_object.after,
                     initial_image + offsetof(Guarded, after),
                     sizeof(recovered_object.after)))
        return 17;
    return 0;
}


// Both out-parameters can alias one slot.  The original stores the primary
// address first and the metadata address second, so the metadata address wins.
int check_shared_output(uint32_t state, uint32_t flags, unsigned pattern) {
    fill_case(recovered_object, pattern, state, flags);
    copy_bytes(&expected_object, &recovered_object, sizeof(Guarded));
    copy_bytes(initial_image, &recovered_object, sizeof(Guarded));
    void* shared = reinterpret_cast<void*>(kSentinelPrimary);
    void** pointer = &shared;
    reset_stub();
    observed_primary = pointer;
    observed_metadata = pointer;
    const int32_t result = rr::recovered::decode_worker_name_buffers(
        &recovered_object.decoder, pointer, pointer);
    if (result != 0) return 1;
    if (stub_calls != 1) return 2;
    if (stub_primary_at_entry != 0 || stub_metadata_at_entry != 0) return 3;
    if (shared != static_cast<void*>(recovered_object.decoder.metadata_structure))
        return 4;
    expected_object.decoder.stream_flags = flags;
    expected_object.decoder.metadata_state =
        (state & 0xFFFFFFFEu) | 0x00000002u;
    if (!bytes_equal(&recovered_object, &expected_object, sizeof(Guarded)))
        return 5;
    return 0;
}

}  // namespace

// The un-recovered helper at original VA 0x0058B720.  It records its receiver
// and the already-cleared outputs, then optionally mutates state/flags so the
// callers-after-helper ordering can be verified.
namespace rr {
namespace recovered {

void AudioDecoder::decode_metadata_names() {
    ++stub_calls;
    stub_this = this;
    stub_state_before = metadata_state;
    stub_primary_at_entry = observed_primary ? *observed_primary
                                             : reinterpret_cast<void*>(kSentinelPrimary);
    stub_metadata_at_entry = observed_metadata ? *observed_metadata
                                               : reinterpret_cast<void*>(kSentinelMetadata);
    if ((stub_mutate & 1u) != 0) metadata_state = stub_new_state;
    if ((stub_mutate & 2u) != 0) stream_flags = stub_new_flags;
}

}  // namespace recovered
}  // namespace rr

extern "C" int test_main() {
    // Oracle-comparable branches: low state bits zero and null decoder.
    const uint32_t safe_states[] = {
        0x00000000u, 0x00000004u, 0x00000008u, 0x00000100u,
        0x00000200u, 0x00000400u, 0x01000000u, 0x80000000u,
        0xFFFFFF00u, 0xFFFFFFFCu, 0x7FFFFFFCu, 0xDEADBEE0u
    };
    const uint32_t any_flags[] = {
        0x00000000u, 0x00000002u, 0xFFFFFFFFu, 0x00000100u, 0x80000000u
    };
    for (unsigned s = 0; s < sizeof(safe_states) / sizeof(safe_states[0]); ++s)
        for (unsigned f = 0; f < sizeof(any_flags) / sizeof(any_flags[0]); ++f)
            for (int out_mode = 0; out_mode < 4; ++out_mode)
                for (unsigned pattern = 0; pattern < 5; ++pattern) {
                    const int status =
                        compare_safe(safe_states[s], any_flags[f], false,
                                     out_mode, pattern);
                    if (status != 0) return 100 + status;
                }

    // Null decoder with arbitrarily flagged state: the null test precedes the
    // state read and the helper in the original.
    const uint32_t null_states[] = {
        0x00000000u, 0x00000001u, 0x00000002u, 0x00000003u,
        0x12345601u, 0x80000002u, 0xFFFFFFFFu, 0xFFFFFFFD
    };
    for (unsigned s = 0; s < sizeof(null_states) / sizeof(null_states[0]); ++s)
        for (unsigned f = 0; f < sizeof(any_flags) / sizeof(any_flags[0]); ++f)
            for (int out_mode = 0; out_mode < 4; ++out_mode)
                for (unsigned pattern = 0; pattern < 5; ++pattern) {
                    const int status =
                        compare_safe(null_states[s], any_flags[f], true,
                                     out_mode, pattern);
                    if (status != 0) return 200 + status;
                }

    // Aliasing edge cases: output zeroing can clear the state/flag fields.
    for (int out_mode = 1; out_mode < 4; ++out_mode)
        for (unsigned pattern = 0; pattern < 5; ++pattern) {
            int status = compare_state_alias(out_mode, pattern);
            if (status != 0) return 300 + status;
            status = compare_flags_alias(out_mode, pattern);
            if (status != 0) return 320 + status;
        }
    for (unsigned pattern = 0; pattern < 5; ++pattern) {
        const int status = compare_null_alias(pattern);
        if (status != 0) return 340 + status;
    }

    // Helper-call path, including helper-made mutations of the two words that
    // are read again afterwards.  These are not runnable against the original
    // because its 0x0058B720 callee is outside the accepted reference set.
    const uint32_t active_states[] = {
        0x00000001u, 0x00000002u, 0x00000003u, 0xFFFFFF01u,
        0xFFFFFF02u, 0xFFFFFF03u, 0x7FFFFFFDu, 0xDEADBEEFu
    };
    const uint32_t active_flags[] = {
        0x00000000u, 0x00000002u, 0xFFFFFFFFu, 0xFFFFFFFDu, 0x80000000u
    };
    const uint32_t new_states[] = {
        0x00000000u, 0x00000001u, 0x00000002u, 0xAAAAAAAAu,
        0xFFFFFFFCu, 0xFFFFFFFDu, 0x80000001u
    };
    const uint32_t new_flags_values[] = {
        0x00000000u, 0x00000002u, 0xFFFFFFFFu, 0xFFFFFFFDu
    };

    for (unsigned s = 0; s < sizeof(active_states) / sizeof(active_states[0]); ++s)
        for (unsigned f = 0; f < sizeof(active_flags) / sizeof(active_flags[0]); ++f)
            for (int out_mode = 0; out_mode < 4; ++out_mode)
                for (unsigned pattern = 0; pattern < 2; ++pattern) {
                    int status = check_active(active_states[s], active_flags[f],
                                              out_mode, 0u, 0u, 0u, pattern);
                    if (status != 0) return 400 + status;
                    for (unsigned n = 0;
                         n < sizeof(new_states) / sizeof(new_states[0]); ++n) {
                        status = check_active(active_states[s], active_flags[f],
                                              out_mode, 1u, new_states[n], 0u,
                                              pattern);
                        if (status != 0) return 420 + status;
                    }
                    for (unsigned n = 0;
                         n < sizeof(new_flags_values) /
                                 sizeof(new_flags_values[0]); ++n) {
                        status = check_active(active_states[s], active_flags[f],
                                              out_mode, 2u, 0u,
                                              new_flags_values[n], pattern);
                        if (status != 0) return 460 + status;
                    }
                    for (unsigned a = 0;
                         a < sizeof(new_states) / sizeof(new_states[0]); ++a)
                        for (unsigned b = 0;
                             b < sizeof(new_flags_values) /
                                     sizeof(new_flags_values[0]); ++b) {
                            status = check_active(
                                active_states[s], active_flags[f], out_mode,
                                3u, new_states[a], new_flags_values[b],
                                pattern);
                            if (status != 0) return 500 + status;
                        }
                }


    for (unsigned s = 0; s < sizeof(active_states) / sizeof(active_states[0]); ++s)
        for (unsigned f = 0; f < sizeof(active_flags) / sizeof(active_flags[0]); ++f)
            for (unsigned pattern = 0; pattern < 2; ++pattern) {
                const int status = check_shared_output(active_states[s],
                                                       active_flags[f], pattern);
                if (status != 0) return 600 + status;
            }

    const char message[] =
        "decode-worker-name-buffers: oracle and helper-path comparisons passed\n";
    test_write(message, sizeof(message) - 1);
    return 0;
}
