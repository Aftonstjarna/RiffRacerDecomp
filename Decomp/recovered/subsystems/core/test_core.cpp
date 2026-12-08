#include "core.hpp"

#include <array>
#include <cassert>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <string>
#include <utility>
#include <vector>

namespace {

using namespace rr::recovered;
using namespace rr::recovered::core;

void test_byte_range_compare() {
    // Zero length reads neither pointer (even null).
    assert(byte_range_compare(nullptr, nullptr, 0u) == 0);
    const std::uint8_t dummy[4] = {1u, 2u, 3u, 4u};
    assert(byte_range_compare(dummy, nullptr, 0u) == 0);
    assert(byte_range_compare(nullptr, dummy, 0u) == 0);

    // Equal buffers across word-loop and tail lengths 0..17.
    std::uint8_t a[24]{};
    std::uint8_t b[24]{};
    for (std::size_t i = 0; i < sizeof(a); ++i) {
        a[i] = static_cast<std::uint8_t>(i * 13u + 5u);
        b[i] = a[i];
    }
    for (std::uint32_t len = 0; len <= 17u; ++len) {
        assert(byte_range_compare(a, b, len) == 0);
        // Unaligned offset check.
        assert(byte_range_compare(a + 1, b + 1, len) == 0);
        assert(byte_range_compare(a + 3, b + 3, len) == 0);
    }

    // Little-endian word trap: byte 0 decides lexicographic order, not LE uint32_t.
    const std::uint8_t le_left[4] = {0x02u, 0x00u, 0x00u, 0x00u};
    const std::uint8_t le_right[4] = {0x01u, 0xffu, 0xffu, 0xffu};
    assert(byte_range_compare(le_left, le_right, 4u) == 1);
    assert(byte_range_compare(le_right, le_left, 4u) == -1);

    // Mismatch at every position 0..3 inside word and in trailing bytes 4..6.
    for (std::size_t pos = 0; pos < 7u; ++pos) {
        std::uint8_t x[8] = {10, 20, 30, 40, 50, 60, 70, 80};
        std::uint8_t y[8] = {10, 20, 30, 40, 50, 60, 70, 80};
        x[pos] = 0x7fu;
        y[pos] = 0x80u;
        assert(byte_range_compare(x, y, 7u) == -1);
        assert(byte_range_compare(y, x, 7u) == 1);
    }

    // Extreme unsigned bytes (0x00 vs 0xff).
    const std::uint8_t lo = 0x00u;
    const std::uint8_t hi = 0xffu;
    assert(byte_range_compare(&lo, &hi, 1u) == -1);
    assert(byte_range_compare(&hi, &lo, 1u) == 1);
}

void test_byte_range_transform_callback() {
    struct TransformTrace {
        std::vector<int> seen_inputs;
    } trace{};

    ByteTransformHooks hooks{};
    hooks.transform = [](int signed_byte, void* user_data) -> int {
        auto* t = static_cast<TransformTrace*>(user_data);
        t->seen_inputs.push_back(signed_byte);
        // Return extra high bits to verify low-8-bit store.
        return 0x76543200 | ((signed_byte + 1) & 0xff);
    };
    hooks.user_data = &trace;

    std::uint8_t src[6] = {0x00u, 0x7fu, 0x80u, 0xffu, 'A', 'Z'};
    std::uint8_t dst[8] = {0xee, 0xee, 0xee, 0xee, 0xee, 0xee, 0xee, 0xee};
    std::uint8_t* out_slot = nullptr;

    // Empty range: begin == end.
    std::uint8_t** ret = byte_range_transform_callback(&out_slot, src, src, dst + 1, hooks);
    assert(ret == &out_slot);
    assert(out_slot == dst + 1);
    assert(trace.seen_inputs.empty());
    assert(dst[1] == 0xeeu);

    // Reversed range: begin > end clamps to zero iterations.
    out_slot = nullptr;
    ret = byte_range_transform_callback(&out_slot, src + 4, src + 1, dst + 2, hooks);
    assert(ret == &out_slot);
    assert(out_slot == dst + 2);
    assert(trace.seen_inputs.empty());

    // Normal range: verifies sign-extension (-128..127) and low-byte truncation.
    ret = byte_range_transform_callback(&out_slot, src, src + 6, dst + 1, hooks);
    assert(ret == &out_slot);
    assert(out_slot == dst + 7);
    assert((trace.seen_inputs == std::vector<int>{0, 127, -128, -1, 65, 90}));
    assert(dst[0] == 0xeeu);
    assert(dst[1] == 0x01u);
    assert(dst[2] == 0x80u);
    assert(dst[3] == 0x81u);
    assert(dst[4] == 0x00u);
    assert(dst[5] == static_cast<std::uint8_t>('B'));
    assert(dst[6] == static_cast<std::uint8_t>('['));
    assert(dst[7] == 0xeeu);

    // In-place ASCII lowercase transform (matches original caller at VA 0x5CFD96).
    ByteTransformHooks lower_hooks{};
    lower_hooks.transform = [](int ch, void*) -> int {
        return (ch >= 'A' && ch <= 'Z') ? (ch + ('a' - 'A')) : ch;
    };
    std::uint8_t cmd[7] = {'-', 'R', 'i', 'F', 'f', '1', '\0'};
    ret = byte_range_transform_callback(&out_slot, cmd, cmd + 6, cmd, lower_hooks);
    assert(ret == &out_slot);
    assert(out_slot == cmd + 6);
    assert(std::memcmp(cmd, "-riff1", 7u) == 0);

    // Overlapping forward transform (destination == begin + 1): byte-sequential propagation.
    std::uint8_t overlap[5] = {10u, 20u, 30u, 40u, 99u};
    ByteTransformHooks inc_hooks{};
    inc_hooks.transform = [](int ch, void*) -> int { return ch + 1; };
    ret = byte_range_transform_callback(&out_slot, overlap, overlap + 3, overlap + 1, inc_hooks);
    assert(ret == &out_slot);
    assert(out_slot == overlap + 4);
    assert(overlap[0] == 10u);
    assert(overlap[1] == 11u);
    assert(overlap[2] == 12u);
    assert(overlap[3] == 13u);
    assert(overlap[4] == 99u);
}

void test_byte_widen_terminated() {
    const std::uint8_t empty[1] = {0u};
    const std::uint8_t sample[6] = {'A', 'B', 0x80u, 0xffu, 'Z', 0u};

    // Capacities 0, 1, 2, 3 all write only a single NUL code unit.
    for (std::uint32_t cap : {0u, 1u, 2u, 3u}) {
        std::uint16_t buf[4] = {0xaaaaU, 0xbbbbU, 0xccccU, 0xddddU};
        byte_widen_terminated(buf, sample, cap);
        assert(buf[0] == 0u);
        assert(buf[1] == 0xbbbbU);

        buf[0] = 0xaaaaU;
        byte_widen_terminated(buf, empty, cap);
        assert(buf[0] == 0u);
        assert(buf[1] == 0xbbbbU);
    }

    // Truncation at odd/even byte capacities (4, 5 -> 1 char + NUL; 6, 7 -> 2 chars + NUL).
    {
        std::uint16_t buf[8]{};
        for (std::uint32_t cap : {4u, 5u}) {
            std::fill(std::begin(buf), std::end(buf), std::uint16_t{0x5555u});
            byte_widen_terminated(buf, sample, cap);
            assert(buf[0] == 'A');
            assert(buf[1] == 0u);
            assert(buf[2] == 0x5555u);
        }
        for (std::uint32_t cap : {6u, 7u}) {
            std::fill(std::begin(buf), std::end(buf), std::uint16_t{0x5555u});
            byte_widen_terminated(buf, sample, cap);
            assert(buf[0] == 'A');
            assert(buf[1] == 'B');
            assert(buf[2] == 0u);
            assert(buf[3] == 0x5555u);
        }
    }

    // Full widening including high bytes 0x80 and 0xff (no sign extension), char16_t overload.
    char16_t wide[8]{};
    std::fill(std::begin(wide), std::end(wide), char16_t{0xbeefu});
    byte_widen_terminated(wide, sample, 12u);
    assert(wide[0] == u'A');
    assert(wide[1] == u'B');
    assert(wide[2] == static_cast<char16_t>(0x0080u));
    assert(wide[3] == static_cast<char16_t>(0x00ffu));
    assert(wide[4] == u'Z');
    assert(wide[5] == u'\0');
    assert(wide[6] == static_cast<char16_t>(0xbeefu));

    // Overlapping source/destination: writing destination[0] (high byte 0x00 on LE)
    // immediately overwrites source[1] before the loop tests *source != 0.
    std::uint16_t overlap[4] = {0x4241u, 0x0043u, 0x7777u, 0x8888u};
    // On little-endian Linux, bytes of overlap are {'A', 'B', 'C', 0x00, ...}.
    // Writing 0x0041 to overlap[0] overwrites byte 1 ('B') with 0x00!
    byte_widen_terminated(overlap, reinterpret_cast<const std::uint8_t*>(overlap), 8u);
    assert(overlap[0] == 0x0041u);
    assert(overlap[1] == 0x0000u);
    assert(overlap[2] == 0x7777u);
}

void test_utf16_terminated_length() {
    const std::uint16_t empty[1] = {0u};
    assert(utf16_terminated_length(empty) == 0u);

    const std::uint16_t text[7] = {'R', 'i', 'f', 'f', 0xd83du, 0xde00u, 0u};
    assert(utf16_terminated_length(text) == 6u);

    const std::uint16_t embedded_nul[5] = {'a', 'b', 0u, 'c', 0u};
    assert(utf16_terminated_length(embedded_nul) == 2u);

    const char16_t wide[] = u"RiffRacer";
    assert(utf16_terminated_length(wide) == 9u);

    const WideStringView view = wide_string_view_from_terminated(wide);
    assert(view.data == wide);
    assert(view.length == 9u);
}

void test_record40_copy_assign() {
    Record40 src{};
    Record40 dst{};
    for (std::uint32_t i = 0; i < 10u; ++i) {
        src.words[i] = 0x10000000u + i * 0x01010101u;
        dst.words[i] = 0xdeadbeefu;
    }

    Record40* ret = record40_copy_assign(&dst, &src);
    assert(ret == &dst);
    for (std::size_t i = 0; i < 10u; ++i) {
        assert(dst.words[i] == src.words[i]);
    }

    // Self-assignment.
    ret = record40_copy_assign(&dst, &dst);
    assert(ret == &dst);
    for (std::size_t i = 0; i < 10u; ++i) {
        assert(dst.words[i] == src.words[i]);
    }

    // Forward partial overlap (dst shifted +4 bytes from src): word 0 propagates
    // through words 1..9 in ascending word order.
    std::array<std::uint32_t, 12> buf{};
    for (std::uint32_t i = 0; i < 12u; ++i) {
        buf[i] = 100u + i;
    }
    auto* overlap_src = reinterpret_cast<const Record40*>(&buf[0]);
    auto* overlap_dst = reinterpret_cast<Record40*>(&buf[1]);
    ret = record40_copy_assign(overlap_dst, overlap_src);
    assert(ret == overlap_dst);
    for (std::size_t i = 0; i <= 10u; ++i) {
        assert(buf[i] == 100u);
    }
    assert(buf[11] == 111u);
}

void test_record40_range_copy() {
    // Empty range (non-null and null destination).
    std::uint8_t dummy[40]{};
    assert(record40_range_copy(dummy, dummy, nullptr) == nullptr);
    assert(record40_range_copy(dummy, dummy, dummy) == dummy);

    // Multi-record copy with guard bytes.
    std::array<Record40, 3> src{};
    for (std::size_t r = 0; r < 3u; ++r) {
        for (std::size_t w = 0; w < 10u; ++w) {
            src[r].words[w] = static_cast<std::uint32_t>((r + 1u) * 0x100u + w);
        }
    }
    std::array<std::uint8_t, 3u * kRecord40Stride + 16u> dst_buf{};
    dst_buf.fill(0xccu);
    void* end = record40_range_copy(src.data(), src.data() + 3, dst_buf.data() + 8);
    assert(end == dst_buf.data() + 8 + 3u * kRecord40Stride);
    for (std::size_t i = 0; i < 8u; ++i) {
        assert(dst_buf[i] == 0xccu);
        assert(dst_buf[8u + 3u * kRecord40Stride + i] == 0xccu);
    }
    assert(std::memcmp(dst_buf.data() + 8, src.data(), 3u * kRecord40Stride) == 0);

    // Null destination skips copy and advances by 40 bytes per record.
    void* null_end = record40_range_copy(src.data(), src.data() + 1, nullptr);
    assert(reinterpret_cast<std::uintptr_t>(null_end) == kRecord40Stride);

    // Unaligned + forward partial overlap (1 word shift).
    std::array<std::uint8_t, kRecord40Stride + 8u> overlap{};
    for (std::size_t i = 0; i < overlap.size(); ++i) {
        overlap[i] = static_cast<std::uint8_t>(i + 1u);
    }
    void* ov_end = record40_range_copy(overlap.data() + 1,
                                       overlap.data() + 1 + kRecord40Stride,
                                       overlap.data() + 5);
    assert(ov_end == overlap.data() + 5 + kRecord40Stride);
    // First 4 bytes at offset 1..4 ({2,3,4,5}) propagate across all 10 words at offset 5..44.
    for (std::size_t w = 0; w < 10u; ++w) {
        assert(overlap[5u + w * 4u + 0u] == 2u);
        assert(overlap[5u + w * 4u + 1u] == 3u);
        assert(overlap[5u + w * 4u + 2u] == 4u);
        assert(overlap[5u + w * 4u + 3u] == 5u);
    }
}

void test_record520_range_helpers() {
    std::vector<Record520> src(2);
    for (std::size_t r = 0; r < 2u; ++r) {
        for (std::size_t i = 0; i < kRecord520Stride; ++i) {
            src[r].bytes[i] = static_cast<std::uint8_t>((r * 73u + i * 17u + 3u) & 0xffu);
        }
    }

    // Empty ranges.
    assert(copy_record520_range(src.data(), src.data(), nullptr) == nullptr);
    assert(construct_record520_range(src.data(), src.data(), nullptr) == nullptr);

    // copy_record520_range (unaligned + guard bytes).
    std::vector<std::uint8_t> dst(2u * kRecord520Stride + 10u, 0xaau);
    void* end1 = copy_record520_range(src.data(), src.data() + 2, dst.data() + 3);
    assert(end1 == dst.data() + 3 + 2u * kRecord520Stride);
    assert(dst[0] == 0xaau && dst[1] == 0xaau && dst[2] == 0xaau);
    assert(dst[3 + 2u * kRecord520Stride] == 0xaau);
    assert(std::memcmp(dst.data() + 3, src.data(), 2u * kRecord520Stride) == 0);

    // construct_record520_range (normal + null-destination skip).
    std::fill(dst.begin(), dst.end(), std::uint8_t{0xbbu});
    void* end2 = construct_record520_range(src.data(), src.data() + 2, dst.data() + 5);
    assert(end2 == dst.data() + 5 + 2u * kRecord520Stride);
    assert(std::memcmp(dst.data() + 5, src.data(), 2u * kRecord520Stride) == 0);

    void* null_end = construct_record520_range(src.data(), src.data() + 1, nullptr);
    assert(reinterpret_cast<std::uintptr_t>(null_end) == kRecord520Stride);

    // Forward 4-byte word overlap on both copy_record520_range and construct_record520_range.
    std::vector<std::uint8_t> ov1(kRecord520Stride + 8u, 0u);
    for (std::size_t i = 0; i < ov1.size(); ++i) {
        ov1[i] = static_cast<std::uint8_t>((i * 5u + 1u) & 0xffu);
    }
    std::vector<std::uint8_t> ov2 = ov1;
    void* r1 = copy_record520_range(ov1.data(), ov1.data() + kRecord520Stride, ov1.data() + 4);
    void* r2 = construct_record520_range(ov2.data(), ov2.data() + kRecord520Stride, ov2.data() + 4);
    assert(r1 == ov1.data() + 4 + kRecord520Stride);
    assert(r2 == ov2.data() + 4 + kRecord520Stride);
    assert(ov1 == ov2);
    for (std::size_t w = 0; w < 130u; ++w) {
        assert(ov1[4u + w * 4u + 0u] == ov1[0u]);
        assert(ov1[4u + w * 4u + 1u] == ov1[1u]);
        assert(ov1[4u + w * 4u + 2u] == ov1[2u]);
        assert(ov1[4u + w * 4u + 3u] == ov1[3u]);
    }
}

void test_copy_record513_range() {
    std::vector<Record513> src(3);
    for (std::size_t r = 0; r < 3u; ++r) {
        for (std::size_t i = 0; i < kRecord513Stride; ++i) {
            src[r].bytes[i] = static_cast<std::uint8_t>((r * 97u + i * 11u + 7u) & 0xffu);
        }
    }

    assert(copy_record513_range(src.data(), src.data(), nullptr) == nullptr);

    std::vector<std::uint8_t> dst(3u * kRecord513Stride + 12u, 0xddu);
    void* end = copy_record513_range(src.data(), src.data() + 3, dst.data() + 5);
    assert(end == dst.data() + 5 + 3u * kRecord513Stride);
    assert(dst[4] == 0xddu);
    assert(dst[5 + 3u * kRecord513Stride] == 0xddu);
    assert(std::memcmp(dst.data() + 5, src.data(), 3u * kRecord513Stride) == 0);
    // Explicitly verify the 513th byte (index 512) of each record.
    for (std::size_t r = 0; r < 3u; ++r) {
        assert(dst[5u + r * kRecord513Stride + 512u] == src[r].bytes[512u]);
    }

    // Null destination skips accesses and advances by 513 bytes.
    void* null_end = copy_record513_range(src.data(), src.data() + 1, nullptr);
    assert(reinterpret_cast<std::uintptr_t>(null_end) == kRecord513Stride);

    // Sub-word overlap (dst = src + 2): REP MOVSD stages 4-byte words before writing,
    // so bytes [0..3] propagate with period 2 across words, and byte 512 reads the written [512].
    std::vector<std::uint8_t> ov(kRecord513Stride + 4u, 0u);
    ov[0] = 0x11u;
    ov[1] = 0x22u;
    ov[2] = 0x33u;
    ov[3] = 0x44u;
    ov[4] = 0x55u;
    ov[5] = 0x66u;
    void* ov_end = copy_record513_range(ov.data(), ov.data() + kRecord513Stride, ov.data() + 2);
    assert(ov_end == ov.data() + 2 + kRecord513Stride);
    // Word 0 loads {0x11,0x22,0x33,0x44} -> stores at [2..5] = {0x11,0x22,0x33,0x44}.
    // Word 1 loads [4..7] = {0x33,0x44,0x00,0x00} -> stores at [6..9].
    assert(ov[2] == 0x11u && ov[3] == 0x22u && ov[4] == 0x33u && ov[5] == 0x44u);
    assert(ov[6] == 0x33u && ov[7] == 0x44u && ov[8] == 0x00u && ov[9] == 0x00u);
}

void test_copy_record36_range() {
    std::array<Record36, 3> src{};
    for (std::size_t r = 0; r < 3u; ++r) {
        for (std::size_t i = 0; i < kRecord36Stride; ++i) {
            src[r].bytes[i] = static_cast<std::uint8_t>(r * 50u + i + 1u);
        }
    }

    assert(copy_record36_range(src.data(), src.data(), nullptr) == nullptr);

    std::array<std::uint8_t, 3u * kRecord36Stride + 8u> dst{};
    dst.fill(0xeeu);
    void* end = copy_record36_range(src.data(), src.data() + 3, dst.data() + 3);
    assert(end == dst.data() + 3 + 3u * kRecord36Stride);
    assert(dst[2] == 0xeeu);
    assert(dst[3 + 3u * kRecord36Stride] == 0xeeu);
    assert(std::memcmp(dst.data() + 3, src.data(), 3u * kRecord36Stride) == 0);

    // Null destination skips accesses and advances by 36 bytes.
    void* null_end = copy_record36_range(src.data(), src.data() + 1, nullptr);
    assert(reinterpret_cast<std::uintptr_t>(null_end) == kRecord36Stride);

    // Partial forward overlap (dst = src + 8): verifies exact 16 / 16 / 4 chunk staging.
    std::array<std::uint8_t, kRecord36Stride + 8u> ov{};
    for (std::size_t i = 0; i < ov.size(); ++i) {
        ov[i] = static_cast<std::uint8_t>(i);
    }
    void* ov_end = copy_record36_range(ov.data(), ov.data() + kRecord36Stride, ov.data() + 8);
    assert(ov_end == ov.data() + 8 + kRecord36Stride);
    // Low 16-byte chunk: [0..15] -> [8..23] gets original {0..15}.
    for (std::size_t i = 0; i < 16u; ++i) {
        assert(ov[8u + i] == static_cast<std::uint8_t>(i));
    }
    // High 16-byte chunk reads [16..31] AFTER low store:
    //   [16..23] now holds {8..15}, [24..31] still holds {24..31}.
    // Stores to [24..39]: [24..31] gets {8..15}, [32..39] gets {24..31}.
    for (std::size_t i = 0; i < 8u; ++i) {
        assert(ov[24u + i] == static_cast<std::uint8_t>(8u + i));
        assert(ov[32u + i] == static_cast<std::uint8_t>(24u + i));
    }
    // Tail 4-byte chunk reads [32..35] AFTER high store ({24,25,26,27}) -> stores to [40..43].
    for (std::size_t i = 0; i < 4u; ++i) {
        assert(ov[40u + i] == static_cast<std::uint8_t>(24u + i));
    }
}

void test_record32_index_reference() {
    std::array<std::uint8_t, 512> arena{};
    RecordIndex32Metadata metadata{};
    metadata.base_index = 5u;

    RecordIndex32Owner owner{};
    owner.records_base = arena.data();

    RecordIndex32 view{};
    view.metadata = &metadata;
    view.owner = &owner;

    RecordReference32 out{};
    RecordReference32* ret = record32_index_reference(view, &out, 3u);
    assert(ret == &out);
    assert(out.table_address == kRecord32ReferenceTableVa);
    assert(out.record == arena.data() + 8u * kRecord32Stride);
    assert(out.owner == &owner);

    // 32-bit wraparound on base_index + index: (0xfffffffe + 5) == 3 -> offset 96.
    metadata.base_index = 0xfffffffeu;
    ret = record32_index_reference(view, &out, 5u);
    assert(ret == &out);
    assert(out.table_address == kRecord32ReferenceTableVa);
    assert(out.record == arena.data() + 3u * kRecord32Stride);
    assert(out.owner == &owner);

    // 32-bit shift wraparound: (0x08000001u << 5) == 32u modulo 2^32.
    metadata.base_index = 0x08000001u;
    ret = record32_index_reference(view, &out, 0u);
    assert(ret == &out);
    assert(out.record == arena.data() + 1u * kRecord32Stride);
    assert(out.owner == &owner);
}

void test_zero_initialize_block64() {
    struct GuardedBlock64 {
        std::uint32_t guard_before = 0x11223344u;
        Block64 block{};
        std::uint32_t guard_after = 0x55667788u;
    } guarded{};

    for (std::uint32_t i = 0; i < 16u; ++i) {
        guarded.block.words[i] = 0xa0000000u + i;
    }

    Block64* ret = zero_initialize_block64(&guarded.block);
    assert(ret == &guarded.block);
    assert(guarded.guard_before == 0x11223344u);
    assert(guarded.guard_after == 0x55667788u);
    for (std::uint32_t word : guarded.block.words) {
        assert(word == 0u);
    }
}

void test_record16_range_copy() {
    std::uint8_t dummy[16]{};
    assert(record16_range_copy(dummy, dummy, nullptr) == nullptr);
    assert(record16_range_copy(dummy, dummy, dummy) == dummy);

    // Single-record null destination skips stores and advances by 16.
    const std::uint8_t single[16] = {
        1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16};
    assert(record16_range_copy(single, single + 16, nullptr) ==
           reinterpret_cast<void*>(std::uintptr_t{16u}));

    // Multi-record copy at unaligned offsets.
    std::array<std::uint8_t, 52> src_buf{};
    std::array<std::uint8_t, 52> dst_buf{};
    for (std::size_t i = 0; i < src_buf.size(); ++i) {
        src_buf[i] = static_cast<std::uint8_t>(i * 7u + 3u);
        dst_buf[i] = 0xaau;
    }
    void* ret = record16_range_copy(src_buf.data() + 1, src_buf.data() + 49, dst_buf.data() + 3);
    assert(ret == dst_buf.data() + 51);
    assert(dst_buf[2] == 0xaau);
    assert(std::memcmp(dst_buf.data() + 3, src_buf.data() + 1, 48u) == 0);
    assert(dst_buf[51] == 0xaau);

    // Forward partial overlap (+4 bytes): word 0 propagates across all 4 words.
    std::array<std::uint32_t, 6> overlap = {10u, 20u, 30u, 40u, 50u, 60u};
    ret = record16_range_copy(&overlap[0], &overlap[4], &overlap[1]);
    assert(ret == &overlap[5]);
    assert(overlap[0] == 10u);
    assert(overlap[1] == 10u);
    assert(overlap[2] == 10u);
    assert(overlap[3] == 10u);
    assert(overlap[4] == 10u);
    assert(overlap[5] == 60u);
}

void test_initialize_four_record20() {
    struct GuardedFour {
        std::uint32_t before = 0x12345678u;
        FourRecord20 block{};
        std::uint32_t after = 0x87654321u;
    } g{};

    for (std::uint32_t i = 0; i < 4u; ++i) {
        auto& r = g.block.records[i];
        r.preserved = 0x11110000u + i;
        r.field04 = 0xaaaa0000u + i;
        r.field08 = 0xbbbb0000u + i;
        r.field0c = 0xcccc0000u + i;
        r.flag10 = 0x7fu;
        r.preserved11[0] = static_cast<std::uint8_t>(0x20u + i);
        r.preserved11[1] = static_cast<std::uint8_t>(0x30u + i);
        r.preserved11[2] = static_cast<std::uint8_t>(0x40u + i);
    }

    FourRecord20* ret = initialize_four_record20(&g.block);
    assert(ret == &g.block);
    assert(g.before == 0x12345678u);
    assert(g.after == 0x87654321u);
    for (std::uint32_t i = 0; i < 4u; ++i) {
        const auto& r = g.block.records[i];
        assert(r.preserved == 0x11110000u + i);
        assert(r.field04 == 0u);
        assert(r.field08 == 0u);
        assert(r.field0c == 0u);
        assert(r.flag10 == 1u);
        assert(r.preserved11[0] == static_cast<std::uint8_t>(0x20u + i));
        assert(r.preserved11[1] == static_cast<std::uint8_t>(0x30u + i));
        assert(r.preserved11[2] == static_cast<std::uint8_t>(0x40u + i));
    }
}

void test_initialize_record52() {
    struct GuardedRecord52 {
        std::uint32_t before = 0xfeedfaceu;
        Record52 rec{};
        std::uint32_t after = 0xcafebabeu;
    } g{};
    g.rec.value00 = 42.5f;
    for (std::uint32_t& w : g.rec.words04) {
        w = 0x5a5a5a5au;
    }
    g.rec.word1c = 0x12345678u;
    g.rec.word20 = 0x9abcdef0u;
    for (float& f : g.rec.values24) {
        f = -99.25f;
    }

    Record52* ret = initialize_record52(&g.rec);
    assert(ret == &g.rec);
    assert(g.before == 0xfeedfaceu);
    assert(g.after == 0xcafebabeu);

    std::uint32_t bits = 0;
    std::memcpy(&bits, &g.rec.value00, 4u);
    assert(bits == 0xbf800000u); // -1.0f
    for (std::uint32_t w : g.rec.words04) {
        assert(w == 0u);
    }
    assert(g.rec.word1c == 0xffffffffu);
    assert(g.rec.word20 == 0u);
    for (float f : g.rec.values24) {
        std::memcpy(&bits, &f, 4u);
        assert(bits == 0x3f800000u); // 1.0f
    }
}

void test_record88_copy_construct() {
    Record88 src{};
    Record88 dst{};
    for (std::uint32_t i = 0; i < 22u; ++i) {
        src.words[i] = 0x20000000u + i * 0x01010101u;
        dst.words[i] = 0xdeadbeefu;
    }

    Record88* ret = record88_copy_construct(&dst, &src);
    assert(ret == &dst);
    for (std::size_t i = 0; i < 22u; ++i) {
        assert(dst.words[i] == src.words[i]);
    }

    // Forward partial overlap (+4 byte shift): word 0 propagates through words 1..21.
    std::array<std::uint32_t, 24> buf{};
    for (std::uint32_t i = 0; i < 24u; ++i) {
        buf[i] = 300u + i;
    }
    auto* overlap_src = reinterpret_cast<const Record88*>(&buf[0]);
    auto* overlap_dst = reinterpret_cast<Record88*>(&buf[1]);
    ret = record88_copy_construct(overlap_dst, overlap_src);
    assert(ret == overlap_dst);
    for (std::size_t i = 0; i <= 22u; ++i) {
        assert(buf[i] == 300u);
    }
    assert(buf[23] == 323u);
}

void test_u32_vector_growth_capacity() {
    // Empty header: capacity 0 -> returns requested.
    VectorHeader32 v{0x1000u, 0x1000u, 0x1000u};
    assert(u32_vector_growth_capacity(v, 0u) == 0u);
    assert(u32_vector_growth_capacity(v, 1u) == 1u);
    assert(u32_vector_growth_capacity(v, 5u) == 5u);

    // Capacity 10 -> geometric 15; picks max(15, requested).
    v = {0x1000u, 0x1010u, 0x1028u};
    assert(u32_vector_growth_capacity(v, 11u) == 15u);
    assert(u32_vector_growth_capacity(v, 15u) == 15u);
    assert(u32_vector_growth_capacity(v, 16u) == 16u);

    // Overflow guard: capacity 0x2aaaaaab -> half 0x15555555 -> 0x3fffffff - half < capacity -> grown = 0.
    // Wait: SAR2(0x7ffffffcu) = 0x1fffffff; half = 0x0fffffff; 0x3fffffff - 0x0fffffff = 0x30000000 >= 0x1fffffff -> 0x2ffffffe.
    v = {0x00000000u, 0x00000000u, 0x7ffffffcu};
    assert(u32_vector_growth_capacity(v, 1u) == 0x2ffffffeu);

    // Wrapped negative byte distance (capacity_end < begin): SAR2 sets top two bits -> capacity >= 0xe0000000 -> overflow fallback -> requested.
    v = {0x1000u, 0x1000u, 0x0ffcu}; // diff = 0xfffffffc -> SAR2 = 0xffffffff
    assert(u32_vector_growth_capacity(v, 7u) == 7u);
    assert(u32_vector_growth_capacity(v, 0u) == 0u);
}

void test_fast_vector_ensure_one_spare() {
    struct Trace {
        std::vector<std::uint32_t> realloc_caps;
        std::vector<std::string> errors;
    } trace{};

    FastU32VectorHooks hooks{};
    hooks.reallocate = [](VectorHeader32* vec, std::uint32_t cap, void* ud) {
        auto* t = static_cast<Trace*>(ud);
        t->realloc_caps.push_back(cap);
        const std::uint32_t len_bytes = vec->end - vec->begin;
        vec->begin = 0x2000u;
        vec->end = vec->begin + len_bytes;
        vec->capacity_end = vec->begin + cap * 4u;
    };
    hooks.length_error = [](const char* msg, void* ud) {
        static_cast<Trace*>(ud)->errors.emplace_back(msg);
    };
    hooks.user_data = &trace;

    // Already has 1 spare slot -> no-op.
    VectorHeader32 v{0x1000u, 0x1008u, 0x100cu};
    fast_vector_ensure_one_spare(&v, 0xdeadbeefu, hooks);
    assert(trace.realloc_caps.empty());
    assert(trace.errors.empty());
    assert(v.begin == 0x1000u);

    // Malformed header where capacity_end < end -> SAR2 negative -> unsigned >= 1 -> no-op.
    v = {0x1000u, 0x1008u, 0x1004u};
    fast_vector_ensure_one_spare(&v, 0u, hooks);
    assert(trace.realloc_caps.empty());

    // Empty vector (0/0) -> grows to required = 1.
    v = {0x1000u, 0x1000u, 0x1000u};
    fast_vector_ensure_one_spare(&v, 0x12345678u, hooks);
    assert((trace.realloc_caps == std::vector<std::uint32_t>{1u}));
    assert(v.begin == 0x2000u && v.end == 0x2000u && v.capacity_end == 0x2004u);

    // Full vector of size 4, cap 4 -> grows by 50% to 6.
    v = {0x1000u, 0x1010u, 0x1010u};
    fast_vector_ensure_one_spare(&v, 99u, hooks);
    assert((trace.realloc_caps == std::vector<std::uint32_t>{1u, 6u}));
    assert(v.capacity_end == 0x2000u + 24u);

    // Wrapped capacity_end - begin (negative SAR2) with spare == 0 (end == capacity_end):
    // size = 0xffffffff, required = 0, geometric term overflows -> grown = 0.
    v = {0x1004u, 0x1000u, 0x1000u};
    fast_vector_ensure_one_spare(&v, 0u, hooks);
    assert((trace.realloc_caps == std::vector<std::uint32_t>{1u, 6u, 0u}));
    assert(trace.errors.empty());
}

void test_fixed_stride_pool_allocate() {
    struct PoolMem {
        std::array<std::uint8_t, 4096> mem{};
        std::uint32_t next_addr = 0x0100u;
        std::vector<std::uint32_t> op_new_sizes;
        std::vector<std::uint32_t> arr_new_sizes;
        std::vector<std::uint32_t> realloc_caps;
        std::vector<std::string> length_errors;

        std::uint32_t alloc(std::uint32_t bytes) {
            const std::uint32_t aligned = (next_addr + 15u) & ~15u;
            assert(aligned + bytes <= mem.size());
            next_addr = aligned + bytes;
            return aligned;
        }
        std::uint32_t read32(std::uint32_t addr) const {
            assert(addr + 4u <= mem.size());
            std::uint32_t v = 0;
            std::memcpy(&v, mem.data() + addr, 4u);
            return v;
        }
        void write32(std::uint32_t addr, std::uint32_t v) {
            assert(addr + 4u <= mem.size());
            std::memcpy(mem.data() + addr, &v, 4u);
        }
        void reallocate(VectorHeader32* vec, std::uint32_t cap) {
            realloc_caps.push_back(cap);
            const std::uint32_t new_base = alloc(cap * 4u);
            const std::uint32_t old_bytes = vec->end - vec->begin;
            if (old_bytes != 0u) {
                std::memcpy(mem.data() + new_base, mem.data() + vec->begin, old_bytes);
            }
            vec->begin = new_base;
            vec->end = new_base + old_bytes;
            vec->capacity_end = new_base + cap * 4u;
        }
        void append(VectorHeader32* vec, const std::uint32_t* val) {
            if (vec->end == vec->capacity_end) {
                const std::uint32_t cur = (vec->capacity_end - vec->begin) / 4u;
                reallocate(vec, cur == 0u ? 1u : cur * 2u);
            }
            write32(vec->end, *val);
            vec->end += 4u;
        }
    } pm{};

    FixedStridePoolHooks hooks{};
    hooks.operator_new = [](std::uint32_t sz, void* ud) -> std::uint32_t {
        auto* m = static_cast<PoolMem*>(ud);
        m->op_new_sizes.push_back(sz);
        return m->alloc(sz == 0u ? 1u : sz);
    };
    hooks.array_new = [](std::uint32_t sz, void* ud) -> std::uint32_t {
        auto* m = static_cast<PoolMem*>(ud);
        m->arr_new_sizes.push_back(sz);
        return m->alloc(sz == 0u ? 1u : sz);
    };
    hooks.append_slot = [](VectorHeader32* vec, const std::uint32_t* val, void* ud) {
        static_cast<PoolMem*>(ud)->append(vec, val);
    };
    hooks.reallocate_slots = [](VectorHeader32* vec, std::uint32_t cap, void* ud) {
        static_cast<PoolMem*>(ud)->reallocate(vec, cap);
    };
    hooks.read_u32 = [](std::uint32_t addr, void* ud) -> std::uint32_t {
        return static_cast<PoolMem*>(ud)->read32(addr);
    };
    hooks.length_error = [](const char* msg, void* ud) {
        static_cast<PoolMem*>(ud)->length_errors.emplace_back(msg);
    };
    hooks.user_data = &pm;

    FixedStridePool pool{};
    pool.block_count = 4u;
    pool.last_stride = 0xabcdef01u;

    // Case 1: requested_size != stride -> direct operator_new.
    const std::uint32_t direct = fixed_stride_pool_allocate(&pool, 24u, 16u, hooks);
    assert(direct != 0u);
    assert(pool.direct_allocations == 1u);
    assert(pool.active_requests == 0u);
    assert(pool.last_stride == 0xabcdef01u);
    assert((pm.op_new_sizes == std::vector<std::uint32_t>{24u}));

    // Case 2: empty free_slots with active_requests == 0 -> allocates 4*16 block,
    // pushes descending slots [base+48, base+32, base+16, base], pops base!
    const std::uint32_t s0 = fixed_stride_pool_allocate(&pool, 16u, 16u, hooks);
    assert(pool.active_requests == 1u);
    assert(pool.last_stride == 16u);
    assert((pm.arr_new_sizes == std::vector<std::uint32_t>{64u}));
    assert((pool.blocks.end - pool.blocks.begin) == 4u);
    assert(pm.read32(pool.blocks.begin) == s0);
    assert((pool.free_slots.end - pool.free_slots.begin) == 12u);

    // Subsequent pops yield ascending addresses base+16, base+32, base+48 (LIFO).
    assert(fixed_stride_pool_allocate(&pool, 16u, 16u, hooks) == s0 + 16u);
    assert(fixed_stride_pool_allocate(&pool, 16u, 16u, hooks) == s0 + 32u);
    assert(fixed_stride_pool_allocate(&pool, 16u, 16u, hooks) == s0 + 48u);
    assert(pool.active_requests == 4u);
    assert(pool.free_slots.begin == pool.free_slots.end);

    // Case 3: empty free_slots with active_requests != 0 -> direct fallback & restore count.
    const std::uint32_t overflow = fixed_stride_pool_allocate(&pool, 16u, 16u, hooks);
    assert(overflow != 0u);
    assert(pool.active_requests == 4u);
    assert(pool.direct_allocations == 2u);
    assert((pm.op_new_sizes == std::vector<std::uint32_t>{24u, 16u}));
    assert(pm.length_errors.empty());
}

void test_allocator_statistics_snapshot() {
    struct FakeHeap {
        std::uint32_t base = 0x10000u;
        std::array<std::uint8_t, 512> bytes{};
        void* expected_lock = reinterpret_cast<void*>(std::uintptr_t{0xbfcbd0u});
        std::vector<int> lock_events;
        AllocatorStatistics* check_zero_target = nullptr;
        std::uint32_t* mutate_end_marker_on_enter = nullptr;

        void clear() { bytes.fill(0xa5u); }
        void put32(std::uint32_t offset, std::uint32_t val) {
            std::memcpy(bytes.data() + offset, &val, 4u);
        }
        std::uint32_t read32(std::uint32_t addr) const {
            assert(addr >= base && (addr - base) + 4u <= bytes.size());
            std::uint32_t val = 0;
            std::memcpy(&val, bytes.data() + (addr - base), 4u);
            return val;
        }
    } heap{};

    std::uint32_t end_marker = 0;
    std::uint32_t initial_bytes = 0;
    std::uint32_t total_bytes = 0;
    std::uint32_t recorded_size = 0;
    std::uint32_t region_start = 0;
    std::uint32_t region_size = 0;

    AllocatorSnapshotEnvironment env{};
    env.end_marker = &end_marker;
    env.initial_bytes = &initial_bytes;
    env.total_bytes = &total_bytes;
    env.recorded_size = &recorded_size;
    env.region_start = &region_start;
    env.region_size = &region_size;
    env.lock = heap.expected_lock;
    env.enter = [](void* lock, void* ud) {
        auto* h = static_cast<FakeHeap*>(ud);
        assert(lock == h->expected_lock);
        h->lock_events.push_back(1);
        if (h->check_zero_target != nullptr) {
            assert(h->check_zero_target->traversed_and_initial_bytes == 0u);
            assert(h->check_zero_target->unflagged_block_count == 0u);
            assert(h->check_zero_target->total_minus_traversed == 0u);
            assert(h->check_zero_target->recorded_size == 0u);
            assert(h->check_zero_target->total_minus_unflagged == 0u);
            assert(h->check_zero_target->unflagged_and_initial_bytes == 0u);
        }
        if (h->mutate_end_marker_on_enter != nullptr) {
            *h->mutate_end_marker_on_enter = 0u;
        }
    };
    env.leave = [](void* lock, void* ud) {
        auto* h = static_cast<FakeHeap*>(ud);
        assert(lock == h->expected_lock);
        h->lock_events.push_back(2);
    };
    env.read_u32 = [](std::uint32_t addr, void* ud) -> std::uint32_t {
        return static_cast<FakeHeap*>(ud)->read32(addr);
    };
    env.user_data = &heap;

    auto run_case = [&](const std::array<std::uint32_t, 6>& expected) {
        AllocatorStatistics out{1, 2, 3, 4, 5, 6};
        heap.lock_events.clear();
        heap.check_zero_target = &out;
        AllocatorStatistics* ret = allocator_statistics_snapshot(&out, env);
        assert(ret == &out);
        assert((heap.lock_events == std::vector<int>{1, 2}));
        assert(out.traversed_and_initial_bytes == expected[0]);
        assert(out.unflagged_block_count == expected[1]);
        assert(out.total_minus_traversed == expected[2]);
        assert(out.recorded_size == expected[3]);
        assert(out.total_minus_unflagged == expected[4]);
        assert(out.unflagged_and_initial_bytes == expected[5]);
    };

    // Case 1: end_marker == 0 -> all zeros.
    heap.clear();
    region_start = heap.base; region_size = 128u; end_marker = 0u;
    initial_bytes = 55u; total_bytes = 1000u; recorded_size = 777u;
    run_case({0u, 0u, 0u, 0u, 0u, 0u});

    // Case 2: alignment skips 5 bytes (+3 -> +8); both flag bits; marker stops traversal.
    heap.clear();
    heap.put32(12u, 17u); // block at +8: size 16, unflagged
    heap.put32(28u, 26u); // block at +24: size 24, flagged (&2)
    heap.put32(52u, 12u); // block at +48: size 12, unflagged
    heap.put32(64u, 7u);  // block at +60: sentinel 7
    region_start = heap.base + 3u; region_size = 120u; end_marker = heap.base + 60u;
    initial_bytes = 100u; total_bytes = 1000u; recorded_size = 777u;
    run_case({184u, 3u, 816u, 777u, 840u, 160u});

    // Case 3: sentinel 7 stops without counting even when end_marker is later.
    end_marker = heap.base + 112u;
    run_case({184u, 3u, 816u, 777u, 840u, 160u});

    // Case 4: marker at first aligned block, region_size 0, wrapped end, wrapped alignment.
    initial_bytes = 0xfffffff0u; total_bytes = 10u; recorded_size = 0x12345678u;
    end_marker = heap.base + 8u;
    run_case({16u, 1u, 0xfffffffau, 0x12345678u, 0xfffffffau, 16u});
    region_start = heap.base; region_size = 0u;
    run_case({16u, 1u, 0xfffffffau, 0x12345678u, 0xfffffffau, 16u});
    region_size = 0xffffffffu;
    run_case({16u, 1u, 0xfffffffau, 0x12345678u, 0xfffffffau, 16u});
    region_start = 0xfffffffdu; region_size = 100u; end_marker = 1u;
    run_case({16u, 1u, 0xfffffffau, 0x12345678u, 0xfffffffau, 16u});

    // Case 5: jump across region boundary and subtraction wrap.
    heap.clear();
    heap.put32(4u, 0x202u);
    region_start = heap.base; region_size = 32u; end_marker = heap.base + 16u;
    initial_bytes = 0u; total_bytes = 100u; recorded_size = 9u;
    run_case({544u, 1u, 0xfffffe44u, 9u, 68u, 32u});

    // Case 6: cursor wraps below region_start after huge flagged block.
    heap.clear();
    heap.put32(4u, (0u - heap.base) | 2u);
    region_start = heap.base; region_size = 32u; end_marker = heap.base + 16u;
    initial_bytes = 7u; total_bytes = 0x200u; recorded_size = 11u;
    const std::uint32_t jump = (0u - heap.base) & ~3u;
    run_case({39u + jump, 1u, 0x200u - (39u + jump), 11u, 0x200u - 39u, 39u});

    // Case 7: end_marker is read AFTER acquiring the lock.
    region_start = heap.base; region_size = 32u; end_marker = heap.base + 8u;
    heap.mutate_end_marker_on_enter = &end_marker;
    run_case({0u, 0u, 0u, 0u, 0u, 0u});
    assert(end_marker == 0u);
    heap.mutate_end_marker_on_enter = nullptr;
}

void test_dispose_three_pointer_record() {
    struct DisposeTrace {
        ThreePointerRecord* rec = nullptr;
        ThreePointerDisposeHooks* hooks = nullptr;
        std::vector<std::pair<int, void*>> events; // 1 = array_delete, 2 = scalar_delete, 3 = swapped scalar_delete
        bool array_swap_attempted = false;
    } trace{};

    std::uint8_t blk0 = 1, blk1 = 2, blk2 = 3;
    ThreePointerRecord rec{};
    rec.owned_00 = &blk0;
    rec.owned_0c = nullptr; // intentionally null to verify unconditional call
    rec.owned_18 = &blk2;
    for (std::uint8_t i = 0; i < 8u; ++i) {
        rec.gap_04[i] = static_cast<std::uint8_t>(0x10u + i);
        rec.gap_10[i] = static_cast<std::uint8_t>(0x20u + i);
    }
    for (std::uint8_t i = 0; i < 4u; ++i) {
        rec.tail_1c[i] = static_cast<std::uint8_t>(0x30u + i);
    }

    ThreePointerDisposeHooks hooks{};
    trace.rec = &rec;
    trace.hooks = &hooks;
    hooks.user_data = &trace;
    hooks.array_delete = [](void* ptr, void* ud) {
        auto* t = static_cast<DisposeTrace*>(ud);
        t->events.emplace_back(1, ptr);
        // Verify earlier fields were cleared immediately after their own call.
        if (t->events.size() == 1u) {
            assert(t->rec->owned_18 == ptr);
            // Attempt to swap both hooks during first call:
            // array_delete must stay cached; scalar_delete must observe swap.
            t->array_swap_attempted = true;
            t->hooks->array_delete = [](void*, void*) { assert(false); };
            t->hooks->scalar_delete = [](void* p, void* u) {
                static_cast<DisposeTrace*>(u)->events.emplace_back(3, p);
            };
        } else if (t->events.size() == 2u) {
            assert(t->rec->owned_18 == nullptr);
            assert(t->rec->owned_0c == nullptr);
        } else if (t->events.size() == 3u) {
            assert(t->rec->owned_18 == nullptr);
            assert(t->rec->owned_0c == nullptr);
            assert(t->rec->owned_00 == ptr);
        }
    };
    hooks.scalar_delete = [](void* ptr, void* ud) {
        static_cast<DisposeTrace*>(ud)->events.emplace_back(2, ptr);
    };

    ThreePointerRecord* ret = dispose_three_pointer_record(&rec, 0x9999u, hooks);
    assert(ret == &rec);
    assert(trace.array_swap_attempted);
    assert(rec.owned_00 == nullptr);
    assert(rec.owned_0c == nullptr);
    assert(rec.owned_18 == nullptr);
    assert(trace.events.size() == 4u);
    assert(trace.events[0].first == 1 && trace.events[0].second == &blk2);
    assert(trace.events[1].first == 1 && trace.events[1].second == nullptr);
    assert(trace.events[2].first == 1 && trace.events[2].second == &blk0);
    assert(trace.events[3].first == 3 && trace.events[3].second == &rec);
    for (std::uint8_t i = 0; i < 8u; ++i) {
        assert(rec.gap_04[i] == static_cast<std::uint8_t>(0x10u + i));
        assert(rec.gap_10[i] == static_cast<std::uint8_t>(0x20u + i));
    }
    for (std::uint8_t i = 0; i < 4u; ++i) {
        assert(rec.tail_1c[i] == static_cast<std::uint8_t>(0x30u + i));
    }
    (void)blk1;
}

void test_recycle_record_pointer_stack() {
    // Normal LIFO pops leave source slots intact.
    RecordPointerOwner owner{};
    RecordPointerStack stack{};
    stack.count = 4u;
    for (std::uint32_t i = 0; i < 4u; ++i) {
        stack.records[i] = 0x1000u + i * 16u;
    }
    for (std::uint32_t i = 0; i < 4u; ++i) {
        recycle_record_pointer_stack(&owner, &stack);
        assert(stack.count == 3u - i);
        assert(owner.recycle_count == i + 1u);
        assert(owner.recycled[i] == 0x1000u + (3u - i) * 16u);
    }
    for (std::uint32_t i = 0; i < 4u; ++i) {
        assert(stack.records[i] == 0x1000u + i * 16u);
    }

    // Destination/count overlap (recycle_count == 4 overwrites recycle_count with value,
    // then increments it to value + 1) and source count==9 reads decremented count (8).
    RecordPointerOwner overlap_owner{};
    RecordPointerStack overlap_stack{};
    overlap_stack.count = 9u;
    overlap_owner.recycle_count = 4u;
    recycle_record_pointer_stack(&overlap_owner, &overlap_stack);
    assert(overlap_stack.count == 8u);
    assert(overlap_owner.recycle_count == 9u);

    // Parallel-word read (count == 6 -> source_index == 5 -> parallel[1]).
    RecordPointerOwner par_owner{};
    RecordPointerStack par_stack{};
    par_stack.parallel[1] = 0x42424242u;
    par_stack.count = 6u;
    par_owner.recycle_count = 1u;
    recycle_record_pointer_stack(&par_owner, &par_stack);
    assert(par_stack.count == 5u);
    assert(par_owner.recycled[1] == 0x42424242u);
    assert(par_owner.recycle_count == 2u);
}

void test_random_range_inclusive() {
    RiffRandom rng{0u};
    // Step 1: mixed = 0x27a39e8f; rotl13 = (mixed << 13) | (mixed >> 19).
    const std::uint32_t m1 = 0x27a39e8fu;
    const std::uint32_t s1 = (m1 << 13u) | (m1 >> 19u);
    const std::uint32_t r1 = random_range_inclusive(&rng, 10u, 20u);
    assert(rng.state == s1);
    assert(r1 == 10u + ((s1 & 0x7fffffffu) % 11u));
    assert(r1 >= 10u && r1 <= 20u);

    // Degenerate single-element range lower == upper always returns lower while advancing state.
    const std::uint32_t m2 = s1 * 39u + 0x27a39e8fu;
    const std::uint32_t s2 = (m2 << 13u) | (m2 >> 19u);
    assert(random_range_inclusive(&rng, 42u, 42u) == 42u);
    assert(rng.state == s2);

    // Full bit-31 masking check: choose state whose updated bit 31 is 1.
    RiffRandom hi{0x12345678u};
    const std::uint32_t m3 = hi.state * 39u + 0x27a39e8fu;
    const std::uint32_t s3 = (m3 << 13u) | (m3 >> 19u);
    const std::uint32_t r3 = random_range_inclusive(&hi, 0u, 0x7fffffffu);
    assert(hi.state == s3);
    assert(r3 == (s3 & 0x7fffffffu));
}

void test_object_flags_channel_enabled() {
    ObjectFlags obj{};
    obj.channel_mask = 0xffffffffu;

    // Only flags with low 3 bits == 7 can return true.
    for (std::uint8_t f = 0; f < 8u; ++f) {
        obj.flags = static_cast<std::uint8_t>(0xf0u | f);
        assert(object_flags_channel_enabled(obj, 0u) == (f == 7u));
    }

    // Channel modulo 32 bit test.
    obj.flags = 7u;
    obj.channel_mask = (1u << 0u) | (1u << 17u) | (1u << 31u);
    for (std::uint32_t ch = 0; ch < 64u; ++ch) {
        const std::uint32_t bit = ch & 31u;
        const bool expected = (bit == 0u || bit == 17u || bit == 31u);
        assert(object_flags_channel_enabled(obj, ch) == expected);
    }
}

struct ArenaWriteRecord {
    std::uint32_t address = 0;
    std::uint32_t value = 0;
};

struct ArenaHookTrace {
    std::vector<void*> cs_locks;
    std::uint32_t va_calls = 0;
    std::uint32_t va_addr = 0;
    std::uint32_t va_size = 0;
    std::uint32_t va_type = 0;
    std::uint32_t va_prot = 0;
    std::uint32_t va_return = 0;
    std::vector<ArenaWriteRecord> writes;
    std::uint32_t build_calls = 0;
    std::uint32_t build_seen_base = 0;
    std::uint32_t build_seen_size = 0;
};

void arena_test_init_cs(void* lock, void* user_data) {
    auto* trace = static_cast<ArenaHookTrace*>(user_data);
    trace->cs_locks.push_back(lock);
}

std::uint32_t arena_test_virtual_alloc(std::uint32_t address,
                                       std::uint32_t size,
                                       std::uint32_t allocation_type,
                                       std::uint32_t protect,
                                       void* user_data) {
    auto* trace = static_cast<ArenaHookTrace*>(user_data);
    ++trace->va_calls;
    trace->va_addr = address;
    trace->va_size = size;
    trace->va_type = allocation_type;
    trace->va_prot = protect;
    return trace->va_return;
}

void arena_test_write_u32(std::uint32_t address,
                          std::uint32_t value,
                          void* user_data) {
    auto* trace = static_cast<ArenaHookTrace*>(user_data);
    trace->writes.push_back({address, value});
}

void arena_test_build_override(GlobalArenaState* state,
                               const GlobalArenaHooks& hooks) {
    auto* trace = static_cast<ArenaHookTrace*>(hooks.user_data);
    ++trace->build_calls;
    trace->build_seen_base = state->arena_base;
    trace->build_seen_size = state->arena_size;
}

void test_arena_build_initial_block() {
    // Test every alignment remainder 0..7.
    for (std::uint32_t rem = 0u; rem < 8u; ++rem) {
        GlobalArenaState state{};
        state.arena_base = 0x10000000u + rem;
        state.list_heads_va = 0x00c00b7cu;

        ArenaHookTrace trace{};
        GlobalArenaHooks hooks{};
        hooks.write_u32 = &arena_test_write_u32;
        hooks.user_data = &trace;

        arena_build_initial_block(&state, hooks);

        const std::uint32_t expected_pad = (rem == 0u) ? 0u : (8u - rem);
        const std::uint32_t expected_aligned = state.arena_base + expected_pad;
        const std::uint32_t expected_free = kGlobalArenaUsableSize - expected_pad;

        assert(state.size_a == kGlobalArenaSize);
        assert(state.size_b == kGlobalArenaSize);
        assert(state.size_c == kGlobalArenaSize);
        assert(state.raw_base == state.arena_base);
        assert(state.base_copy == state.arena_base);
        assert(state.aligned_base == expected_aligned);
        assert(state.free_size == expected_free);
        assert(state.free_block == expected_aligned);

        for (std::uint32_t i = 0u; i < kGlobalArenaListHeadCount; ++i) {
            const std::uint32_t sentinel = 0x00c00b7cu + i * 8u;
            assert(state.list_heads[i].fd == sentinel);
            assert(state.list_heads[i].bk == sentinel);
        }

        assert(trace.writes.size() == 2u);
        assert(trace.writes[0].address == expected_aligned + 4u);
        assert(trace.writes[0].value == (expected_free | 1u));
        assert(trace.writes[1].address == expected_aligned + expected_free + 4u);
        assert(trace.writes[1].value == kGlobalArenaFencepostHeader);
    }
}

void test_arena_initialize_once() {
    int lock_a_obj = 1;
    int lock_b_obj = 2;

    // 1) Already initialized: returns immediately without calling any hooks.
    {
        GlobalArenaState state{};
        state.arena_base = 0x20000000u;
        state.lock_a = &lock_a_obj;
        state.lock_b = &lock_b_obj;

        ArenaHookTrace trace{};
        trace.va_return = 0x30000000u;
        GlobalArenaHooks hooks{};
        hooks.initialize_critical_section = &arena_test_init_cs;
        hooks.virtual_alloc = &arena_test_virtual_alloc;
        hooks.write_u32 = &arena_test_write_u32;
        hooks.build_initial_block = &arena_test_build_override;
        hooks.user_data = &trace;

        arena_initialize_once(&state, hooks);
        assert(trace.cs_locks.empty());
        assert(trace.va_calls == 0u);
        assert(trace.build_calls == 0u);
        assert(trace.writes.empty());
        assert(state.arena_base == 0x20000000u);
    }

    // 2) Uninitialized with build override hook: verifies exact call contract.
    {
        GlobalArenaState state{};
        state.lock_a = &lock_a_obj;
        state.lock_b = &lock_b_obj;

        ArenaHookTrace trace{};
        trace.va_return = 0x12340003u;
        GlobalArenaHooks hooks{};
        hooks.initialize_critical_section = &arena_test_init_cs;
        hooks.virtual_alloc = &arena_test_virtual_alloc;
        hooks.build_initial_block = &arena_test_build_override;
        hooks.user_data = &trace;

        arena_initialize_once(&state, hooks);
        assert(trace.cs_locks.size() == 2u);
        assert(trace.cs_locks[0] == &lock_a_obj);
        assert(trace.cs_locks[1] == &lock_b_obj);
        assert(trace.va_calls == 1u);
        assert(trace.va_addr == 0u);
        assert(trace.va_size == kGlobalArenaSize);
        assert(trace.va_type == kVirtualAllocCommitReserve);
        assert(trace.va_prot == kVirtualAllocPageReadWrite);
        assert(trace.build_calls == 1u);
        assert(trace.build_seen_base == 0x12340003u);
        assert(trace.build_seen_size == kGlobalArenaSize);
    }

    // 3) Linked end-to-end: arena_initialize_once -> arena_build_initial_block
    //    -> allocator_statistics_snapshot.
    {
        GlobalArenaState state{};
        state.lock_a = &lock_a_obj;
        state.lock_b = &lock_b_obj;

        ArenaHookTrace trace{};
        trace.va_return = 0x40000005u; // pad = 3
        GlobalArenaHooks hooks{};
        hooks.initialize_critical_section = &arena_test_init_cs;
        hooks.virtual_alloc = &arena_test_virtual_alloc;
        hooks.write_u32 = &arena_test_write_u32;
        hooks.user_data = &trace;

        arena_initialize_once(&state, hooks);
        assert(state.aligned_base == 0x40000008u);
        assert(state.free_size == kGlobalArenaUsableSize - 3u);
        assert(trace.writes.size() == 2u);

        // Second call is a no-op.
        arena_initialize_once(&state, hooks);
        assert(trace.va_calls == 1u);
        assert(trace.writes.size() == 2u);

        // Snapshot the freshly initialized arena via allocator_statistics_snapshot.
        AllocatorSnapshotEnvironment snap_env{};
        snap_env.end_marker = &state.aligned_base;
        snap_env.initial_bytes = &state.free_size;
        snap_env.total_bytes = &state.size_a;
        snap_env.recorded_size = &state.size_b;
        snap_env.region_start = &state.base_copy;
        snap_env.region_size = &state.size_c;
        snap_env.lock = state.lock_a;

        AllocatorStatistics stats{};
        allocator_statistics_snapshot(&stats, snap_env);
        assert(stats.unflagged_block_count == 1u);
        assert(stats.traversed_and_initial_bytes == kGlobalArenaSize - 3u);
        assert(stats.unflagged_and_initial_bytes == kGlobalArenaSize - 3u);
        assert(stats.total_minus_traversed == 3u);
        assert(stats.total_minus_unflagged == 3u);
        assert(stats.recorded_size == kGlobalArenaSize);
    }
}

void test_pool32_table_initialize() {
    struct GuardedTable {
        std::uint8_t head_guard[16]{};
        Pool32Table table{};
        std::uint8_t tail_guard[16]{};
    };

    GuardedTable guarded{};
    std::memset(guarded.head_guard, 0x5au, sizeof(guarded.head_guard));
    guarded.table.flag = 0xa5u;
    for (std::size_t i = 0u; i < kPool32TableEntryCount; ++i) {
        guarded.table.entries[i].words[0] = 0xa5a5a5a5u;
        guarded.table.entries[i].words[1] = 0xa5a5a5a5u;
        guarded.table.entries[i].words[2] = 0xa5a5a5a5u;
    }
    std::memset(guarded.tail_guard, 0x3cu, sizeof(guarded.tail_guard));

    pool32_table_initialize(&guarded.table, 0x12345678u);

    assert(guarded.table.flag == 0u);
    for (std::size_t i = 0u; i < kPool32TableEntryCount; ++i) {
        assert(guarded.table.entries[i].words[0] == 0u);
        assert(guarded.table.entries[i].words[1] == 0u);
        assert(guarded.table.entries[i].words[2] == 0u);
    }
    for (std::size_t i = 0u; i < sizeof(guarded.head_guard); ++i) {
        assert(guarded.head_guard[i] == 0x5au);
        assert(guarded.tail_guard[i] == 0x3cu);
    }
}

void test_pool32_chain_set_bitmap() {
    Pool32Node pool[40]{};
    std::uint32_t bitmap[4] = {0x00000002u, 0x80000000u, 0u, 0xaaaaaaaau};

    Pool32BitmapState state{};
    // Place pool_base at &pool[2] so pool[0] and pool[1] lie before pool_base
    // (wrapping to huge 32-bit offsets >= bit_count).
    state.pool_base = &pool[2];
    state.bitmap = bitmap;
    state.bit_count = 66u; // Allows slots 0..32 (bit indices 0, 2, ..., 64); slot 33 -> bit 66 out of range.

    // Null head is a safe no-op.
    pool32_chain_set_bitmap(nullptr, state);
    assert(bitmap[0] == 0x00000002u);

    // Link chain: slot 0 (&pool[2]) -> slot 15 (&pool[17]) -> slot 16 (&pool[18])
    //          -> slot 32 (&pool[34]) -> slot 33 (&pool[35], out-of-bounds)
    //          -> before-base (&pool[1], wrapped out-of-bounds).
    pool[2].next = &pool[17];
    pool[17].next = &pool[18];
    pool[18].next = &pool[34];
    pool[34].next = &pool[35];
    pool[35].next = &pool[1];
    pool[1].next = nullptr;

    pool32_chain_set_bitmap(&pool[2], state);

    // Expected bits:
    //   slot 0  -> bit 0  (word 0, mask 1 << 0)
    //   slot 15 -> bit 30 (word 0, mask 1 << 30)
    //   slot 16 -> bit 32 (word 1, mask 1 << 0)
    //   slot 32 -> bit 64 (word 2, mask 1 << 0)
    //   slot 33 -> bit 66 (skipped: >= 66)
    //   pool[1] -> wrapped delta -32 -> bit_index 0x0ffffffe (skipped: >= 66)
    assert(bitmap[0] == (0x00000002u | (1u << 0u) | (1u << 30u)));
    assert(bitmap[1] == (0x80000000u | (1u << 0u)));
    assert(bitmap[2] == (1u << 0u));
    assert(bitmap[3] == 0xaaaaaaaau);
}

struct StringPoolTestEnv {
    std::vector<std::uint8_t> storage;
    std::uint32_t alloc_calls = 0;
    std::size_t last_alloc_size = 0;
    std::uint32_t zero_calls = 0;
    std::size_t last_zero_size = 0;
    std::uint32_t commit_calls = 0;
    std::uint8_t* last_commit_block = nullptr;
    std::uint32_t last_commit_bytes = 0;
};

void* string_pool_alloc_hook(std::size_t size, void* user_data) {
    auto* env = static_cast<StringPoolTestEnv*>(user_data);
    ++env->alloc_calls;
    env->last_alloc_size = size;
    env->storage.assign(size, 0xeeu);
    return env->storage.data();
}

void string_pool_zero_hook(void* ptr, std::size_t size, void* user_data) {
    auto* env = static_cast<StringPoolTestEnv*>(user_data);
    ++env->zero_calls;
    env->last_zero_size = size;
    std::memset(ptr, 0, size);
}

void string_pool_commit_override(std::uint32_t* offset_slot,
                                 StringPoolArena* arena,
                                 std::uint8_t* block,
                                 const char* source,
                                 std::uint32_t aligned_bytes,
                                 void* user_data) {
    auto* env = static_cast<StringPoolTestEnv*>(user_data);
    ++env->commit_calls;
    env->last_commit_block = block;
    env->last_commit_bytes = aligned_bytes;
    pool_block_commit(offset_slot, *arena, block, source, aligned_bytes);
}

std::uint32_t read_arena_u32(const StringPoolArena& arena, std::size_t offset) {
    std::uint32_t v = 0u;
    std::memcpy(&v, arena.base + offset, sizeof(v));
    return v;
}

void write_arena_u32(StringPoolArena& arena, std::size_t offset, std::uint32_t v) {
    std::memcpy(arena.base + offset, &v, sizeof(v));
}

void test_pool_block_commit() {
    std::vector<std::uint8_t> buf(256u, 0u);
    StringPoolArena arena{buf.data(), buf.size()};

    // Layout:
    //   +0:  sentinel 0x80000001 (8 bytes)
    //   +8:  free non-terminal block, size=32 (4 units), prev=8 (1 unit)
    //   +40: allocated terminal block, size=16 (2 units), prev=32 (4 units)
    write_arena_u32(arena, 0u, kStringPoolInitialHeader0);
    write_arena_u32(arena, 8u, (1u << 15u) | 4u);
    write_arena_u32(arena, 40u, kStringPoolAllocatedBit | kStringPoolTerminalBit | (4u << 15u) | 2u);

    // 1) Non-terminal split: allocate 8 bytes out of the 32-byte hole at +8.
    std::uint32_t slot = 0xdeadbeefu;
    pool_block_commit(&slot, arena, arena.base + 8u, "abc", 8u);
    assert(slot == 8u);
    assert(read_arena_u32(arena, 8u) == (kStringPoolAllocatedBit | (1u << 15u) | 1u));
    assert(std::strcmp(reinterpret_cast<const char*>(arena.base + 12u), "abc") == 0);
    // Remainder at +16: free, non-terminal, fwd=3 (24 bytes), bwd=1 (8 bytes).
    assert(read_arena_u32(arena, 16u) == ((1u << 15u) | 3u));
    // Following block at +40: bwd updated from 4 to 3; allocated/terminal/fwd preserved.
    assert(read_arena_u32(arena, 40u) ==
           (kStringPoolAllocatedBit | kStringPoolTerminalBit | (3u << 15u) | 2u));

    // 2) Exact-size non-terminal commit into the 24-byte remainder at +16.
    std::uint32_t slot2 = 0u;
    pool_block_commit(&slot2, arena, arena.base + 16u, "0123456789abcdef", 24u);
    assert(slot2 == 16u);
    assert(read_arena_u32(arena, 16u) == (kStringPoolAllocatedBit | (1u << 15u) | 3u));
    assert(std::strcmp(reinterpret_cast<const char*>(arena.base + 20u), "0123456789abcdef") == 0);
    // Block at +40 remains untouched.
    assert(read_arena_u32(arena, 40u) ==
           (kStringPoolAllocatedBit | kStringPoolTerminalBit | (3u << 15u) | 2u));

    // 3) Exact-size terminal commit: set +40 free + terminal, commit 16 bytes.
    write_arena_u32(arena, 40u, kStringPoolTerminalBit | (3u << 15u) | 2u);
    std::uint32_t slot3 = 0u;
    pool_block_commit(&slot3, arena, arena.base + 40u, "hello", 16u);
    assert(slot3 == 40u);
    assert(read_arena_u32(arena, 40u) ==
           (kStringPoolAllocatedBit | kStringPoolTerminalBit | (3u << 15u) | 2u));
    assert(std::strcmp(reinterpret_cast<const char*>(arena.base + 44u), "hello") == 0);
}

void test_pool_string_allocate() {
    StringPoolTestEnv env{};
    StringPoolArena arena{};
    StringPoolHooks hooks{};
    hooks.allocate_arena = &string_pool_alloc_hook;
    hooks.zero_arena = &string_pool_zero_hook;
    hooks.commit_block = &string_pool_commit_override;
    hooks.user_data = &env;

    // 1) Lazy initialization occurs even for an empty string, then clears *slot = 0.
    std::uint32_t slot = 0x99999999u;
    pool_string_allocate(&slot, "", &arena, hooks);
    assert(env.alloc_calls == 1u);
    assert(env.last_alloc_size == kStringPoolArenaSize);
    assert(env.zero_calls == 1u);
    assert(env.last_zero_size == kStringPoolArenaSize);
    assert(env.commit_calls == 0u);
    assert(slot == 0u);
    assert(read_arena_u32(arena, 0u) == kStringPoolInitialHeader0);
    assert(read_arena_u32(arena, 8u) == kStringPoolInitialHeader8);

    // 2) Alignment checks: len=3 -> 3+5=8; len=4 -> 4+5=9 -> 16; len=11 -> 16; len=12 -> 24.
    std::uint32_t s3 = 0u;
    pool_string_allocate(&s3, "abc", &arena, hooks);
    assert(env.alloc_calls == 1u); // No re-allocation.
    assert(env.commit_calls == 1u);
    assert(env.last_commit_bytes == 8u);
    assert(s3 == 8u);

    std::uint32_t s4 = 0u;
    pool_string_allocate(&s4, "abcd", &arena, hooks);
    assert(env.last_commit_bytes == 16u);
    assert(s4 == 16u);

    std::uint32_t s12 = 0u;
    pool_string_allocate(&s12, "0123456789ab", &arena, hooks);
    assert(env.last_commit_bytes == 24u);
    assert(s12 == 32u);

    // 3) Exhaustion leaves destination slot unchanged.
    std::vector<std::uint8_t> small_buf(32u, 0u);
    StringPoolArena tiny{small_buf.data(), small_buf.size()};
    write_arena_u32(tiny, 0u, kStringPoolInitialHeader0);
    // Only 8 free bytes left, terminal.
    write_arena_u32(tiny, 8u, kStringPoolTerminalBit | (1u << 15u) | 1u);
    std::uint32_t exhausted_slot = 0x42424242u;
    StringPoolHooks direct_hooks{};
    pool_string_allocate(&exhausted_slot, "too_long_for_8_bytes", &tiny, direct_hooks);
    assert(exhausted_slot == 0x42424242u);
}

void test_pool_slot_release_and_roundtrip() {
    // 1) Zero slot is a no-op even when arena.base is null.
    {
        StringPoolArena null_arena{};
        std::uint32_t zero_slot = 0u;
        pool_slot_release(&zero_slot, null_arena);
        assert(zero_slot == 0u);
    }

    // 2) Full allocate / split / first-fit reuse / 3-way coalesce round-trip.
    StringPoolTestEnv env{};
    StringPoolArena arena{};
    StringPoolHooks hooks{};
    hooks.allocate_arena = &string_pool_alloc_hook;
    hooks.zero_arena = &string_pool_zero_hook;
    hooks.user_data = &env;

    std::uint32_t a = 0u, b = 0u, c = 0u, d = 0u;
    pool_string_allocate(&a, "alpha_block", &arena, hooks);   // len=11 -> 16B at +8
    pool_string_allocate(&b, "beta_block", &arena, hooks);    // len=10 -> 16B at +24
    pool_string_allocate(&c, "gamma_block", &arena, hooks);   // len=11 -> 16B at +40
    assert(a == 8u && b == 24u && c == 40u);

    // Free middle block B (neither A nor C is free).
    pool_slot_release(&b, arena);
    assert(b == 0u);
    assert(read_arena_u32(arena, 24u) == ((2u << 15u) | 2u));

    // Allocate D ("hi", 8B): first-fit should split B's 16B hole at +24!
    pool_string_allocate(&d, "hi", &arena, hooks);
    assert(d == 24u);
    assert(std::strcmp(reinterpret_cast<const char*>(arena.base + 28u), "hi") == 0);
    // Remainder hole of 8B at +32; C at +40 must now have bwd=1 (8B).
    assert(read_arena_u32(arena, 32u) == ((1u << 15u) | 1u));
    assert((read_arena_u32(arena, 40u) & kStringPoolBackwardSpanMask) == (1u << 15u));

    // Free A (+8): predecessor is arena.base (+0), never coalesced!
    pool_slot_release(&a, arena);
    assert(a == 0u);
    assert(read_arena_u32(arena, 0u) == kStringPoolInitialHeader0);
    assert(read_arena_u32(arena, 8u) == ((1u << 15u) | 2u));

    // Free D (+24): coalesces BOTH forward with +32 (8B free) AND backward with A (+8, 16B free)
    // -> single 32B free block at +8, updating C's (+40) backward span to 4 (32B)!
    pool_slot_release(&d, arena);
    assert(d == 0u);
    assert(read_arena_u32(arena, 8u) == ((1u << 15u) | 4u));
    assert((read_arena_u32(arena, 40u) & kStringPoolBackwardSpanMask) == (4u << 15u));

    // Free C (+40): coalesces forward with terminal tail AND backward with +8
    // -> entire 128 KiB arena returns to exact initial header 0x4000bfff at +8!
    pool_slot_release(&c, arena);
    assert(c == 0u);
    assert(read_arena_u32(arena, 0u) == kStringPoolInitialHeader0);
    assert(read_arena_u32(arena, 8u) == kStringPoolInitialHeader8);

    // 3) Exact-size terminal block allocation and release on an exact-sized buffer
    //    (verifies terminal bounds safety and backward coalesce).
    std::vector<std::uint8_t> exact_buf(40u, 0u);
    StringPoolArena exact{exact_buf.data(), exact_buf.size()};
    write_arena_u32(exact, 0u, kStringPoolInitialHeader0);
    write_arena_u32(exact, 8u, (1u << 15u) | 2u); // free 16B at +8
    write_arena_u32(exact, 24u, kStringPoolAllocatedBit | kStringPoolTerminalBit | (2u << 15u) | 2u); // alloc terminal 16B at +24
    std::uint32_t term_slot = 24u;
    pool_slot_release(&term_slot, exact);
    assert(term_slot == 0u);
    // Coalesced with +8 into a 32B free terminal block at +8.
    assert(read_arena_u32(exact, 8u) == (kStringPoolTerminalBit | (1u << 15u) | 4u));
}

void test_u16_vector_reallocate() {
    struct Trace {
        std::vector<std::size_t> alloc_sizes;
        std::vector<void*> freed_ptrs;
        std::vector<std::size_t> move_sizes;
        int bad_alloc_calls = 0;
        bool fail_next_alloc = false;
    } trace{};

    U16VectorHooks hooks{};
    hooks.allocate = [](std::size_t bytes, void* ud) -> void* {
        auto* t = static_cast<Trace*>(ud);
        t->alloc_sizes.push_back(bytes);
        if (t->fail_next_alloc) {
            return nullptr;
        }
        return ::operator new(bytes, std::nothrow);
    };
    hooks.deallocate = [](void* ptr, void* ud) {
        auto* t = static_cast<Trace*>(ud);
        t->freed_ptrs.push_back(ptr);
        ::operator delete(ptr);
    };
    hooks.move_bytes = [](void* dst, const void* src, std::size_t bytes, void* ud) -> void* {
        auto* t = static_cast<Trace*>(ud);
        t->move_sizes.push_back(bytes);
        if (bytes != 0u) {
            return std::memmove(dst, src, bytes);
        }
        return dst;
    };
    hooks.on_bad_alloc = [](void* ud) { ++static_cast<Trace*>(ud)->bad_alloc_calls; };
    hooks.user_data = &trace;

    U16Vector vec{};

    // Overflow (> 0x7fffffff) triggers on_bad_alloc without allocating or mutating.
    assert(!u16_vector_reallocate(vec, 0x80000000u, hooks));
    assert(trace.bad_alloc_calls == 1);
    assert(trace.alloc_sizes.empty());
    assert(vec.begin == nullptr && vec.end == nullptr && vec.capacity_end == nullptr);

    // OOM triggers on_bad_alloc without mutating vector.
    trace.fail_next_alloc = true;
    assert(!u16_vector_reallocate(vec, 4u, hooks));
    assert(trace.bad_alloc_calls == 2);
    assert((trace.alloc_sizes == std::vector<std::size_t>{8u}));
    assert(vec.begin == nullptr);

    // Initial allocation from empty vector (old_begin == nullptr -> no deallocate).
    trace.fail_next_alloc = false;
    assert(u16_vector_reallocate(vec, 4u, hooks));
    assert(vec.begin != nullptr);
    assert(vec.end == vec.begin);
    assert(vec.capacity_end == vec.begin + 4u);
    assert(trace.freed_ptrs.empty());
    assert((trace.move_sizes == std::vector<std::size_t>{0u}));

    vec.begin[0] = 0x1111u;
    vec.begin[1] = 0x2222u;
    vec.begin[2] = 0x3333u;
    vec.end = vec.begin + 3u;
    void* const first_buf = vec.begin;

    // Grow to 8 elements: copies 6 bytes, frees old buffer, preserves contents.
    assert(u16_vector_reallocate(vec, 8u, hooks));
    assert(vec.begin != nullptr && vec.begin != first_buf);
    assert(vec.end == vec.begin + 3u);
    assert(vec.capacity_end == vec.begin + 8u);
    assert((trace.freed_ptrs == std::vector<void*>{first_buf}));
    assert(trace.move_sizes.back() == 6u);
    assert(vec.begin[0] == 0x1111u && vec.begin[1] == 0x2222u && vec.begin[2] == 0x3333u);

    // Zero-capacity shrink of empty logical vector frees buffer and nulls all pointers.
    void* const second_buf = vec.begin;
    vec.end = vec.begin;
    assert(u16_vector_reallocate(vec, 0u, hooks));
    assert(vec.begin == nullptr && vec.end == nullptr && vec.capacity_end == nullptr);
    assert((trace.freed_ptrs == std::vector<void*>{first_buf, second_buf}));
    assert(trace.move_sizes.back() == 0u);
}

void test_u16_vector_ensure_spare() {
    struct Spy {
        std::vector<std::uint32_t> realloc_caps;
        std::string length_err;
    } spy{};

    U16VectorHooks hooks{};
    hooks.reallocate_override = [](U16Vector*, std::uint32_t cap, void* ud) -> bool {
        static_cast<Spy*>(ud)->realloc_caps.push_back(cap);
        return true;
    };
    hooks.on_length_error = [](const char* msg, void* ud) {
        static_cast<Spy*>(ud)->length_err = msg;
    };
    hooks.user_data = &spy;

    // Sufficient spare -> no reallocation.
    std::uint16_t backing[10]{};
    U16Vector vec{backing, backing + 3u, backing + 7u};
    assert(u16_vector_ensure_spare(vec, 4u, hooks));
    assert(spy.realloc_caps.empty());

    // 1.5x growth: cap = 4, size = 4, count = 1 -> grown = 6 (4 + 2).
    vec = {backing, backing + 4u, backing + 4u};
    assert(u16_vector_ensure_spare(vec, 1u, hooks));
    assert((spy.realloc_caps == std::vector<std::uint32_t>{6u}));

    // Required exceeds 1.5x growth: cap = 4, size = 4, count = 10 -> grown = 14.
    assert(u16_vector_ensure_spare(vec, 10u, hooks));
    assert((spy.realloc_caps == std::vector<std::uint32_t>{6u, 14u}));

    // Exceeding kU16VectorMaxSize (0x7fffffff) reports "vector<T> too long".
    // Synthetic 32-bit addresses: begin = 0x1000, size = 0x30000000 (0x60000000 bytes).
    U16Vector large{};
    large.begin = reinterpret_cast<std::uint16_t*>(std::uintptr_t{0x1000u});
    large.end = reinterpret_cast<std::uint16_t*>(std::uintptr_t{0x1000u} + std::uintptr_t{0x60000000u});
    large.capacity_end = large.end;
    assert(!u16_vector_ensure_spare(large, 0x50000000u, hooks));
    assert(spy.length_err == kVectorTooLongErrorMessage);

    // Wrapped SAR-1 capacity (0xc0000000 bytes -> 0xe0000000u elements) triggers
    // the 1.5x growth overflow clamp to 0 and falls back to required = size + count.
    U16Vector wrapped{};
    wrapped.begin = reinterpret_cast<std::uint16_t*>(std::uintptr_t{0x1000u});
    wrapped.end = reinterpret_cast<std::uint16_t*>(std::uintptr_t{0x1000u} + std::uintptr_t{0xc0000000u});
    wrapped.capacity_end = wrapped.end;
    assert(u16_vector_ensure_spare(wrapped, 5u, hooks));
    assert(spy.realloc_caps.back() == 0xe0000005u);

    // End-to-end real allocation through default hooks.
    U16Vector live{};
    assert(u16_vector_ensure_spare(live, 3u));
    assert(live.begin != nullptr);
    assert(live.end == live.begin);
    assert(live.capacity_end == live.begin + 3u);
    assert(u16_vector_reallocate(live, 0u));
}

void test_u16_vector_append_one_and_resize() {
    // Custom allocator that poisons freed memory to catch stale aliased pointers.
    struct PoisonAlloc {
        int allocs = 0;
        int frees = 0;
        std::vector<std::pair<void*, std::size_t>> live;
    } alloc{};

    U16VectorHooks hooks{};
    hooks.allocate = [](std::size_t bytes, void* ud) -> void* {
        auto* a = static_cast<PoisonAlloc*>(ud);
        ++a->allocs;
        void* p = ::operator new(bytes, std::nothrow);
        if (p != nullptr) {
            a->live.push_back({p, bytes});
        }
        return p;
    };
    hooks.deallocate = [](void* ptr, void* ud) {
        auto* a = static_cast<PoisonAlloc*>(ud);
        ++a->frees;
        for (auto it = a->live.begin(); it != a->live.end(); ++it) {
            if (it->first == ptr) {
                std::memset(ptr, 0xdd, it->second);
                a->live.erase(it);
                break;
            }
        }
        ::operator delete(ptr);
    };
    hooks.user_data = &alloc;

    U16Vector vec{};
    const std::uint16_t v0 = 0x1001u;
    const std::uint16_t v1 = 0x2002u;
    assert(u16_vector_append_one(vec, &v0, hooks));
    assert(vec.end - vec.begin == 1);
    assert(vec.capacity_end - vec.begin == 1);
    assert(vec.begin[0] == v0);

    // Append aliased element &vec.begin[0] while at full capacity (triggers reallocation + poison).
    assert(u16_vector_append_one(vec, &vec.begin[0], hooks));
    assert(vec.end - vec.begin == 2);
    assert(vec.begin[0] == v0 && vec.begin[1] == v0);

    // Append external value, then aliased middle element across another growth.
    assert(u16_vector_append_one(vec, &v1, hooks));
    assert(vec.end - vec.begin == 3);
    assert(vec.begin[2] == v1);
    assert(u16_vector_append_one(vec, &vec.begin[2], hooks));
    assert(vec.end - vec.begin == 4);
    assert(vec.begin[3] == v1);

    // Resize: equal size is a no-op (fill_value untouched/nullable).
    const int allocs_before = alloc.allocs;
    assert(u16_vector_resize(vec, 4u, nullptr, hooks));
    assert(alloc.allocs == allocs_before);
    assert(vec.end - vec.begin == 4);

    // Resize: shrink drops trailing elements without reallocating.
    assert(u16_vector_resize(vec, 2u, nullptr, hooks));
    assert(alloc.allocs == allocs_before);
    assert(vec.end - vec.begin == 2);

    // Resize: grow with aliased element &vec.begin[0] forcing reallocation & old-buffer poison.
    assert(u16_vector_resize(vec, 10u, &vec.begin[0], hooks));
    assert(vec.end - vec.begin == 10);
    for (std::size_t i = 0u; i < 10u; ++i) {
        assert(vec.begin[i] == v0);
    }

    // Resize: grow with external fill_value.
    const std::uint16_t ext_fill = 0xbeefu;
    assert(u16_vector_resize(vec, 13u, &ext_fill, hooks));
    assert(vec.end - vec.begin == 13);
    assert(vec.begin[9] == v0);
    assert(vec.begin[10] == ext_fill && vec.begin[11] == ext_fill && vec.begin[12] == ext_fill);

    // Clean up via zero-capacity reallocate.
    vec.end = vec.begin;
    assert(u16_vector_reallocate(vec, 0u, hooks));
    assert(alloc.live.empty());

    // Null vector.end guard when ensure_spare_override leaves end == nullptr.
    U16VectorHooks null_end_hooks{};
    int ensure_calls = 0;
    null_end_hooks.ensure_spare_override = [](U16Vector*, std::uint32_t count, void* ud) -> bool {
        assert(count == 1u);
        ++(*static_cast<int*>(ud));
        return true;
    };
    null_end_hooks.user_data = &ensure_calls;
    U16Vector null_vec{};
    assert(u16_vector_append_one(null_vec, &v0, null_end_hooks));
    assert(ensure_calls == 1);
    assert(reinterpret_cast<std::uintptr_t>(null_vec.end) == sizeof(std::uint16_t));
}

void test_u32_allocate_and_reallocate() {
    struct Trace {
        std::vector<std::size_t> alloc_sizes;
        std::vector<void*> freed_ptrs;
        std::vector<std::size_t> move_sizes;
        int bad_allocs = 0;
        bool fail_alloc = false;
    } trace{};

    U32VectorHooks hooks{};
    hooks.allocate = [](std::size_t bytes, void* ud) -> void* {
        auto* t = static_cast<Trace*>(ud);
        t->alloc_sizes.push_back(bytes);
        return t->fail_alloc ? nullptr : ::operator new(bytes, std::nothrow);
    };
    hooks.deallocate = [](void* ptr, void* ud) {
        auto* t = static_cast<Trace*>(ud);
        t->freed_ptrs.push_back(ptr);
        ::operator delete(ptr);
    };
    hooks.move_bytes = [](void* dst, const void* src, std::size_t bytes, void* ud) -> void* {
        auto* t = static_cast<Trace*>(ud);
        t->move_sizes.push_back(bytes);
        return bytes != 0u ? std::memmove(dst, src, bytes) : dst;
    };
    hooks.on_bad_alloc = [](void* ud) { ++static_cast<Trace*>(ud)->bad_allocs; };
    hooks.user_data = &trace;

    // u32_allocate: count == 0 returns nullptr without calling allocate or on_bad_alloc.
    assert(u32_allocate(0u, hooks) == nullptr);
    assert(trace.alloc_sizes.empty());
    assert(trace.bad_allocs == 0);

    // u32_allocate: overflow (> 0x3fffffff) calls on_bad_alloc without allocating.
    assert(u32_allocate(0x40000000u, hooks) == nullptr);
    assert(trace.alloc_sizes.empty());
    assert(trace.bad_allocs == 1);

    // u32_allocate: OOM calls on_bad_alloc and returns nullptr.
    trace.fail_alloc = true;
    assert(u32_allocate(5u, hooks) == nullptr);
    assert((trace.alloc_sizes == std::vector<std::size_t>{20u}));
    assert(trace.bad_allocs == 2);

    // u32_allocate: normal allocation.
    trace.fail_alloc = false;
    std::uint32_t* raw = u32_allocate(4u, hooks);
    assert(raw != nullptr);
    assert(trace.alloc_sizes.back() == 16u);
    raw[0] = 0xdeadbeefu;
    raw[3] = 0xcafebabeu;
    ::operator delete(raw);

    // u32_vector_reallocate: overflow & OOM leave vector unchanged.
    U32Vector vec{};
    assert(!u32_vector_reallocate(vec, 0x40000000u, hooks));
    assert(trace.bad_allocs == 3);
    trace.fail_alloc = true;
    assert(!u32_vector_reallocate(vec, 3u, hooks));
    assert(trace.bad_allocs == 4);
    assert(vec.begin == nullptr);

    // u32_vector_reallocate: grow from empty, populate, grow again, shrink to 0.
    trace.fail_alloc = false;
    assert(u32_vector_reallocate(vec, 3u, hooks));
    assert(vec.begin != nullptr && vec.end == vec.begin && vec.capacity_end == vec.begin + 3u);
    vec.begin[0] = 101u;
    vec.begin[1] = 202u;
    vec.end = vec.begin + 2u;
    void* const old_buf = vec.begin;

    assert(u32_vector_reallocate(vec, 6u, hooks));
    assert(vec.begin != old_buf);
    assert(vec.end == vec.begin + 2u);
    assert(vec.capacity_end == vec.begin + 6u);
    assert(vec.begin[0] == 101u && vec.begin[1] == 202u);
    assert((trace.freed_ptrs == std::vector<void*>{old_buf}));
    assert(trace.move_sizes.back() == 8u);

    void* const second_buf = vec.begin;
    vec.end = vec.begin;
    assert(u32_vector_reallocate(vec, 0u, hooks));
    assert(vec.begin == nullptr && vec.end == nullptr && vec.capacity_end == nullptr);
    assert((trace.freed_ptrs == std::vector<void*>{old_buf, second_buf}));
}

void test_u32_vector_init_memmove_copy_assign_and_cleanup() {
    struct Trace {
        std::vector<std::size_t> move_sizes;
        std::vector<void*> freed;
        std::string length_err;
        int bad_allocs = 0;
        bool fail_alloc = false;
    } trace{};

    U32VectorHooks hooks{};
    hooks.allocate = [](std::size_t bytes, void* ud) -> void* {
        return static_cast<Trace*>(ud)->fail_alloc ? nullptr
                                                   : ::operator new(bytes, std::nothrow);
    };
    hooks.deallocate = [](void* ptr, void* ud) {
        static_cast<Trace*>(ud)->freed.push_back(ptr);
        ::operator delete(ptr);
    };
    hooks.move_bytes = [](void* dst, const void* src, std::size_t bytes, void* ud) -> void* {
        static_cast<Trace*>(ud)->move_sizes.push_back(bytes);
        return bytes != 0u ? std::memmove(dst, src, bytes) : dst;
    };
    hooks.on_length_error = [](const char* msg, void* ud) {
        static_cast<Trace*>(ud)->length_err = msg;
    };
    hooks.on_bad_alloc = [](void* ud) { ++static_cast<Trace*>(ud)->bad_allocs; };
    hooks.user_data = &trace;

    // 1) u32_vector_initialize_capacity: always zeroes fields first.
    std::uint32_t sentinel[2]{};
    U32Vector v{sentinel, sentinel + 1u, sentinel + 2u};
    assert(!u32_vector_initialize_capacity(v, 0u, hooks));
    assert(v.begin == nullptr && v.end == nullptr && v.capacity_end == nullptr);

    v = {sentinel, sentinel + 1u, sentinel + 2u};
    assert(!u32_vector_initialize_capacity(v, 0x40000000u, hooks));
    assert(v.begin == nullptr && v.end == nullptr && v.capacity_end == nullptr);
    assert(trace.length_err == kVectorTooLongErrorMessage);

    trace.fail_alloc = true;
    v = {sentinel, sentinel + 1u, sentinel + 2u};
    assert(!u32_vector_initialize_capacity(v, 4u, hooks));
    assert(v.begin == nullptr && v.end == nullptr && v.capacity_end == nullptr);
    assert(trace.bad_allocs == 1);

    trace.fail_alloc = false;
    assert(u32_vector_initialize_capacity(v, 4u, hooks));
    assert(v.begin != nullptr && v.end == v.begin && v.capacity_end == v.begin + 4u);

    // 2) u32_range_memmove_end: copy + overlapping forward shift.
    std::uint32_t src_arr[5] = {10u, 20u, 30u, 40u, 50u};
    std::uint32_t* moved_end = u32_range_memmove_end(src_arr, src_arr + 4u, v.begin, hooks);
    assert(moved_end == v.begin + 4u);
    assert(v.begin[0] == 10u && v.begin[1] == 20u && v.begin[2] == 30u && v.begin[3] == 40u);
    assert(trace.move_sizes.back() == 16u);
    // Overlapping move within src_arr: shift [0..3) -> [1..4).
    std::uint32_t* overlap_end = u32_range_memmove_end(src_arr, src_arr + 3u, src_arr + 1u, hooks);
    assert(overlap_end == src_arr + 4u);
    assert(src_arr[0] == 10u && src_arr[1] == 10u && src_arr[2] == 20u && src_arr[3] == 30u && src_arr[4] == 50u);
    u32_vector_cleanup_element(&v, hooks);
    assert(v.begin == nullptr && v.end == nullptr && v.capacity_end == nullptr);

    // 3) u32_vector_copy_assign: all 5 branches.
    std::uint32_t src_data[6] = {1u, 2u, 3u, 4u, 5u, 6u};
    U32Vector src{src_data, src_data + 6u, src_data + 6u};
    U32Vector dst{};

    // Branch 1: self-assignment no-op.
    assert(u32_vector_copy_assign(&src, &src, hooks) == &src);
    assert(src.end == src_data + 6u);

    // Branch C (src_size > dst_capacity): allocates 6, copies all 6.
    trace.move_sizes.clear();
    assert(u32_vector_copy_assign(&dst, &src, hooks) == &dst);
    assert(dst.begin != nullptr && dst.end == dst.begin + 6u && dst.capacity_end == dst.begin + 6u);
    for (std::size_t i = 0u; i < 6u; ++i) {
        assert(dst.begin[i] == src_data[i]);
    }
    assert((trace.move_sizes == std::vector<std::size_t>{24u}));

    // Branch A (src_size <= dst_size): shrinks dst->end with single memmove, keeps capacity.
    U32Vector src2{src_data + 2u, src_data + 4u, src_data + 6u}; // {3, 4}
    std::uint32_t* const retained_buf = dst.begin;
    trace.move_sizes.clear();
    assert(u32_vector_copy_assign(&dst, &src2, hooks) == &dst);
    assert(dst.begin == retained_buf);
    assert(dst.end == retained_buf + 2u);
    assert(dst.capacity_end == retained_buf + 6u);
    assert(dst.begin[0] == 3u && dst.begin[1] == 4u);
    assert((trace.move_sizes == std::vector<std::size_t>{8u}));

    // Branch B (dst_size < src_size <= dst_capacity): split 2-piece memmove (2 elems + 3 elems).
    U32Vector src5{src_data, src_data + 5u, src_data + 6u}; // {1, 2, 3, 4, 5}
    trace.move_sizes.clear();
    assert(u32_vector_copy_assign(&dst, &src5, hooks) == &dst);
    assert(dst.begin == retained_buf);
    assert(dst.end == retained_buf + 5u);
    assert(dst.capacity_end == retained_buf + 6u);
    for (std::size_t i = 0u; i < 5u; ++i) {
        assert(dst.begin[i] == src_data[i]);
    }
    assert((trace.move_sizes == std::vector<std::size_t>{8u, 12u}));

    // Branch 2: empty source clears logical size while retaining allocation.
    U32Vector empty_src{src_data, src_data, src_data + 6u};
    assert(u32_vector_copy_assign(&dst, &empty_src, hooks) == &dst);
    assert(dst.begin == retained_buf);
    assert(dst.end == retained_buf);
    assert(dst.capacity_end == retained_buf + 6u);

    // Branch C with allocation failure: frees old buffer, zeroes dst, skips copy_elements.
    std::uint32_t big_data[8] = {10u, 20u, 30u, 40u, 50u, 60u, 70u, 80u};
    U32Vector big_src{big_data, big_data + 8u, big_data + 8u};
    U32VectorHooks fail_hooks = hooks;
    trace.fail_alloc = true;
    trace.freed.clear();
    fail_hooks.copy_elements_override = [](const std::uint32_t*,
                                           const std::uint32_t*,
                                           std::uint32_t*,
                                           void*) -> std::uint32_t* {
        assert(false && "copy_elements must not be called when initialize_capacity fails");
        return nullptr;
    };
    assert(u32_vector_copy_assign(&dst, &big_src, fail_hooks) == &dst);
    assert((trace.freed == std::vector<void*>{retained_buf}));
    assert(dst.begin == nullptr && dst.end == nullptr && dst.capacity_end == nullptr);
    trace.fail_alloc = false;

    // 4) u32_vector_cleanup_element: null begin leaves end/capacity_end untouched.
    U32Vector null_begin{nullptr, sentinel + 1u, sentinel + 2u};
    trace.freed.clear();
    u32_vector_cleanup_element(&null_begin, hooks);
    assert(trace.freed.empty());
    assert(null_begin.begin == nullptr);
    assert(null_begin.end == sentinel + 1u);
    assert(null_begin.capacity_end == sentinel + 2u);

    // 5) u32_vector_range_cleanup: empty range and mixed live/null-begin array.
    U32Vector arr[4]{};
    assert(u32_vector_initialize_capacity(arr[0], 2u, hooks));
    arr[1] = {nullptr, sentinel + 1u, sentinel + 2u};
    assert(u32_vector_initialize_capacity(arr[2], 3u, hooks));
    arr[3] = {nullptr, sentinel, sentinel + 1u};
    void* const p0 = arr[0].begin;
    void* const p2 = arr[2].begin;

    trace.freed.clear();
    u32_vector_range_cleanup(arr, arr, hooks, 0x1111u, 0x2222u);
    assert(trace.freed.empty());

    u32_vector_range_cleanup(arr, arr + 4u, hooks, 0x3333u, 0x4444u);
    assert((trace.freed == std::vector<void*>{p0, p2}));
    assert(arr[0].begin == nullptr && arr[0].end == nullptr && arr[0].capacity_end == nullptr);
    assert(arr[1].begin == nullptr && arr[1].end == sentinel + 1u && arr[1].capacity_end == sentinel + 2u);
    assert(arr[2].begin == nullptr && arr[2].end == nullptr && arr[2].capacity_end == nullptr);
    assert(arr[3].begin == nullptr && arr[3].end == sentinel && arr[3].capacity_end == sentinel + 1u);
}

void test_record6_capacity_growth() {
    // Standard 1.5x growth when capacity fits under 0x2aaaaaaa.
    VectorHeader32 h{};
    h.begin = 0x1000u;
    h.end = 0x1000u;
    h.capacity_end = 0x1000u + 10u * 6u; // capacity = 10 -> grown = 15
    assert(record6_capacity_growth(h, 0u) == 15u);
    assert(record6_capacity_growth(h, 14u) == 15u);
    assert(record6_capacity_growth(h, 15u) == 15u);
    assert(record6_capacity_growth(h, 16u) == 16u);

    // Odd capacity floors half: capacity = 7 -> half = 3 -> grown = 10.
    h.capacity_end = 0x1000u + 7u * 6u;
    assert(record6_capacity_growth(h, 8u) == 10u);

    // Zero capacity falls back to requested.
    h.capacity_end = h.begin;
    assert(record6_capacity_growth(h, 0u) == 0u);
    assert(record6_capacity_growth(h, 1u) == 1u);

    // Non-multiple byte span truncates toward zero (e.g. 11 bytes -> 1 element).
    h.capacity_end = h.begin + 11u;
    assert(record6_capacity_growth(h, 0u) == 1u);

    // Maximum positive signed 32-bit byte difference:
    // 0x7ffffffe / 6 == 0x7fffffff / 6 == 0x15555555 -> half = 0x0aaaaaaa -> grown = 0x1fffffff.
    h.begin = 0x1000u;
    h.capacity_end = h.begin + 0x7ffffffeu;
    assert(record6_capacity_growth(h, 0u) == 0x1fffffffu);
    h.capacity_end = h.begin + 0x7fffffffu;
    assert(record6_capacity_growth(h, 0u) == 0x1fffffffu);
    assert(record6_capacity_growth(h, 0x20000000u) == 0x20000000u);

    // Byte differences >= 0x80000000 wrap as signed-negative capacities (high unsigned values)
    // and trigger the 0x2aaaaaaa overflow guard -> grown = 0 -> returns requested.
    h.capacity_end = h.begin + 0x1c71c71cu * 6u; // 0xaaaaaa98 (signed negative)
    assert(record6_capacity_growth(h, 0u) == 0u);
    assert(record6_capacity_growth(h, 42u) == 42u);

    // Signed-negative byte difference wraps as negative capacity (high unsigned value)
    // and triggers the overflow guard (grown = 0 -> returns requested).
    h.begin = 0x2000u;
    h.capacity_end = 0x2000u - 12u; // diff = -12 -> capacity = -2 (0xfffffffe)
    assert(record6_capacity_growth(h, 0u) == 0u);
    assert(record6_capacity_growth(h, 77u) == 77u);

    // Exact 0x80000000u boundary (INT32_MIN).
    h.begin = 0x80000000u;
    h.capacity_end = 0x00000000u;
    assert(record6_capacity_growth(h, 123u) == 123u);
}

void test_pointer_range_has_state_six_or_seven() {
    struct Memory32 {
        std::vector<std::pair<std::uint32_t, std::uint32_t>> words;
        int read_count = 0;

        static std::uint32_t read(std::uint32_t addr, void* ud) {
            auto* self = static_cast<Memory32*>(ud);
            ++self->read_count;
            for (const auto& kv : self->words) {
                if (kv.first == addr) {
                    return kv.second;
                }
            }
            return 0u;
        }
    };

    Memory32 mem{};
    const PointerRangeStateHooks hooks{&Memory32::read, &mem};

    // Empty, partial (< 4 bytes), and signed-negative ranges do zero reads and return false.
    assert(!pointer_range_has_state_six_or_seven(0xdeadbeefu, 0, {0x1000u, 0x1000u, 0x2000u}, hooks));
    assert(!pointer_range_has_state_six_or_seven(0u, 0, {0x1000u, 0x1003u, 0x2000u}, hooks));
    assert(!pointer_range_has_state_six_or_seven(0u, 0, {0x2000u, 0x1ffcu, 0x2000u}, hooks));
    assert(!pointer_range_has_state_six_or_seven(0u, 0, {0x0000u, 0x80000000u, 0u}, hooks));
    assert(mem.read_count == 0);

    // Three entries: states 5, 6, 0 at index 2 (offset = 2*100 + 0xd4 = 0x19c).
    const std::uint32_t table = 0x10000u;
    const std::uint32_t obj0 = 0x20000u;
    const std::uint32_t obj1 = 0x30000u;
    const std::uint32_t obj2 = 0x40000u;
    mem.words = {
        {table + 0u, obj0},
        {table + 4u, obj1},
        {table + 8u, obj2},
        {obj0 + 2u * 100u + 0xd4u, 5u},
        {obj1 + 2u * 100u + 0xd4u, 6u},
        // Early-exit check: obj2 is never read after obj1 matches state 6.
        {obj2 + 2u * 100u + 0xd4u, 7u},
    };
    assert(pointer_range_has_state_six_or_seven(
        0x12345678u, 2, {table, table + 12u, table + 16u}, hooks));
    assert(mem.read_count == 4); // obj0 ptr + state, obj1 ptr + state

    // State 7 match on final entry, and non-matching state 8 / 0x80000006.
    mem.read_count = 0;
    mem.words[4].second = 0x80000006u;
    assert(pointer_range_has_state_six_or_seven(
        0u, 2, {table, table + 12u, table + 16u}, hooks));
    assert(mem.read_count == 6);

    mem.words[5].second = 8u;
    assert(!pointer_range_has_state_six_or_seven(
        0u, 2, {table, table + 12u, table + 16u}, hooks));

    // Negative index wraps in 32-bit unsigned arithmetic: index = -1 -> offset = 0xd4 - 100 = 112 (0x70).
    mem.words.push_back({obj0 + 0x70u, 7u});
    assert(pointer_range_has_state_six_or_seven(
        0u, -1, {table, table + 4u, table + 4u}, hooks));

    // Native-pointer convenience overload (positive and negative indices).
    std::array<std::uint8_t, 512> native_a{};
    std::array<std::uint8_t, 512> native_b{};
    auto write_le32 = [](std::uint8_t* dst, std::uint32_t v) {
        dst[0] = static_cast<std::uint8_t>(v);
        dst[1] = static_cast<std::uint8_t>(v >> 8u);
        dst[2] = static_cast<std::uint8_t>(v >> 16u);
        dst[3] = static_cast<std::uint8_t>(v >> 24u);
    };
    write_le32(native_a.data() + 0xd4u + 100u, 5u);
    write_le32(native_b.data() + 0xd4u + 100u, 7u);
    const std::uint8_t* ptrs[2] = {native_a.data(), native_b.data()};
    assert(!pointer_range_has_state_six_or_seven(0u, 1, ptrs, ptrs));
    assert(!pointer_range_has_state_six_or_seven(0u, 1, ptrs, ptrs + 1));
    assert(pointer_range_has_state_six_or_seven(0u, 1, ptrs, ptrs + 2));

    // Negative index -1 -> +112 on native overload.
    write_le32(native_a.data() + 112u, 6u);
    assert(pointer_range_has_state_six_or_seven(0u, -1, ptrs, ptrs + 1));
}

void test_stream_append_u16_be() {
    std::array<std::uint8_t, 16> buf{};
    buf.fill(0xaau);

    BigEndianByteStream stream{};
    stream.unknown00 = 0x11111111u;
    stream.unknown04 = 0x22222222u;
    stream.buffer = buf.data();
    stream.unknown0c = 0x33333333u;
    stream.unknown10 = 0x44444444u;
    stream.cursor = 2u;
    stream.unknown18 = 0x55555555u;

    // Upper 16 bits are ignored; writes high byte then low byte.
    stream_append_u16_be(&stream, 0xdead1234u);
    assert(stream.cursor == 4u);
    assert(buf[1] == 0xaau);
    assert(buf[2] == 0x12u);
    assert(buf[3] == 0x34u);
    assert(buf[4] == 0xaau);

    stream_append_u16_be(&stream, 0x0000ff01u);
    assert(stream.cursor == 6u);
    assert(buf[4] == 0xffu);
    assert(buf[5] == 0x01u);
    assert(stream.unknown00 == 0x11111111u);
    assert(stream.unknown04 == 0x22222222u);
    assert(stream.unknown0c == 0x33333333u);
    assert(stream.unknown10 == 0x44444444u);
    assert(stream.unknown18 == 0x55555555u);

    // Self-aliasing: buffer points to the stream object itself and the first
    // byte write mutates the low byte of stream.cursor, which is reloaded
    // before the second byte write.
    BigEndianByteStream aliased{};
    aliased.buffer = reinterpret_cast<std::uint8_t*>(&aliased);
    const std::uint32_t cursor_offset =
        static_cast<std::uint32_t>(offsetof(BigEndianByteStream, cursor));
    aliased.cursor = cursor_offset;
    // First byte writes 0x00 into low byte of cursor (making cursor = 0),
    // then ++cursor makes cursor = 1, then second byte writes 0x5a at offset 1
    // (byte 1 of unknown00), then ++cursor makes cursor = 2.
    stream_append_u16_be(&aliased, 0x005au);
    assert(aliased.cursor == 2u);
    assert(reinterpret_cast<const std::uint8_t*>(&aliased)[1] == 0x5au);
}

void test_record40_vector_reallocate() {
    struct Trace {
        int alloc_calls = 0;
        int free_calls = 0;
        int bad_alloc_calls = 0;
        std::size_t last_alloc_bytes = 0;
        bool fail_alloc = false;
        std::vector<void*> freed;

        static void* alloc(std::size_t bytes, void* ud) {
            auto* self = static_cast<Trace*>(ud);
            ++self->alloc_calls;
            self->last_alloc_bytes = bytes;
            if (self->fail_alloc) {
                return nullptr;
            }
            return ::operator new(bytes, std::nothrow);
        }
        static void dealloc(void* ptr, void* ud) {
            auto* self = static_cast<Trace*>(ud);
            ++self->free_calls;
            self->freed.push_back(ptr);
            ::operator delete(ptr);
        }
        static void bad_alloc(void* ud) {
            auto* self = static_cast<Trace*>(ud);
            ++self->bad_alloc_calls;
        }
    };

    Trace trace{};
    Record40VectorHooks hooks{};
    hooks.allocate = &Trace::alloc;
    hooks.deallocate = &Trace::dealloc;
    hooks.on_bad_alloc = &Trace::bad_alloc;
    hooks.user_data = &trace;

    Record40Vector vec{};

    // Overflow (> 0x06666666) invokes on_bad_alloc without allocating.
    assert(!record40_vector_reallocate(vec, kRecord40VectorMaxSize + 1u, hooks));
    assert(trace.bad_alloc_calls == 1);
    assert(trace.alloc_calls == 0);
    assert(vec.begin == nullptr && vec.end == nullptr && vec.capacity_end == nullptr);

    // OOM invokes on_bad_alloc and leaves vector untouched.
    trace.fail_alloc = true;
    assert(!record40_vector_reallocate(vec, 3u, hooks));
    assert(trace.bad_alloc_calls == 2);
    assert(trace.alloc_calls == 1);
    assert(trace.last_alloc_bytes == 120u);
    assert(vec.begin == nullptr);

    // Initial allocation of 3 records (120 bytes).
    trace.fail_alloc = false;
    assert(record40_vector_reallocate(vec, 3u, hooks));
    assert(vec.begin != nullptr);
    assert(vec.end == vec.begin);
    assert(vec.capacity_end == vec.begin + 3u);

    // Populate 2 records and grow to 5 records.
    for (std::uint32_t w = 0u; w < 10u; ++w) {
        vec.begin[0].words[w] = 0x100u + w;
        vec.begin[1].words[w] = 0x200u + w;
    }
    vec.end = vec.begin + 2u;
    void* const old_buf = vec.begin;

    assert(record40_vector_reallocate(vec, 5u, hooks));
    assert(trace.free_calls == 1);
    assert(trace.freed[0] == old_buf);
    assert(vec.end - vec.begin == 2);
    assert(vec.capacity_end - vec.begin == 5);
    for (std::uint32_t w = 0u; w < 10u; ++w) {
        assert(vec.begin[0].words[w] == 0x100u + w);
        assert(vec.begin[1].words[w] == 0x200u + w);
    }

    // Reallocate empty vector to 0 frees old buffer and zeroes header.
    vec.end = vec.begin;
    void* const buf2 = vec.begin;
    assert(record40_vector_reallocate(vec, 0u, hooks));
    assert(trace.free_calls == 2);
    assert(trace.freed[1] == buf2);
    assert(vec.begin == nullptr && vec.end == nullptr && vec.capacity_end == nullptr);
}

void test_record56_float44_less() {
    Record56 a{};
    Record56 b{};
    a.key44 = -2.5f;
    b.key44 = 1.25f;
    assert(record56_float44_less(&a, &b));
    assert(!record56_float44_less(&b, &a));
    assert(!record56_float44_less(&a, &a));

    // Signed zero equality.
    a.key44 = -0.0f;
    b.key44 = +0.0f;
    assert(!record56_float44_less(&a, &b));
    assert(!record56_float44_less(&b, &a));

    // Infinities and NaNs: unordered comparisons must return false.
    const float inf = std::numeric_limits<float>::infinity();
    const float qnan = std::numeric_limits<float>::quiet_NaN();
    a.key44 = -inf;
    b.key44 = inf;
    assert(record56_float44_less(&a, &b));
    assert(!record56_float44_less(&b, &a));

    a.key44 = qnan;
    b.key44 = 0.0f;
    assert(!record56_float44_less(&a, &b));
    assert(!record56_float44_less(&b, &a));
    assert(!record56_float44_less(&a, &a));
}

void test_nested_record_counts_and_predicates() {
    NestedRecordOwner owner{};
    assert(nested_primary_record_count(owner) == 0u);
    assert(nested_record_count(owner) == 0u);
    assert(nested_resource44_count(owner) == 0u);

    NestedPrimaryDescriptor primary{};
    primary.unknown00 = 0xaaaaaaaau;
    primary.unknown04 = 0xbbbbbbbbu;
    primary.count08 = 0x12345678u;

    NestedRecordDescriptor secondary{};
    secondary.count14 = 0x00c0ffeeu;
    secondary.unknown18 = 0xdeadbeefu;
    secondary.count1c = 0xfeedfaceu;

    owner.primary_descriptor = &primary;
    owner.record_descriptor = &secondary;
    assert(nested_primary_record_count(owner) == 0x12345678u);
    assert(nested_record_count(owner) == 0x00c0ffeeu);
    assert(nested_resource44_count(owner) == 0xfeedfaceu);

    // handle_record_flag10_present
    RecordFlag10Handle handle{};
    assert(!handle_record_flag10_present(handle));

    FlaggedRecord10 rec{};
    rec.flag10 = 0u;
    handle.record = &rec;
    assert(!handle_record_flag10_present(handle));

    rec.flag10 = 1u;
    assert(handle_record_flag10_present(handle));
    rec.flag10 = 0x80u;
    assert(handle_record_flag10_present(handle));

    // object_field78_present
    ObjectField78 obj{};
    assert(!object_field78_present(obj));
    obj.field78 = 1u;
    assert(object_field78_present(obj));
    obj.field78 = 0x80000000u;
    assert(object_field78_present(obj));
    obj.field78 = 0u;
    assert(!object_field78_present(obj));
}

void test_random_sign_float_and_abs_float() {
    // random_sign_float uses the exact same state transition as random_range_inclusive.
    RiffRandom r1{0x12345678u};
    RiffRandom r2{0x12345678u};
    int positives = 0;
    int negatives = 0;
    for (int i = 0; i < 64; ++i) {
        const float sign = random_sign_float(&r1);
        (void)random_range_inclusive(&r2, 0u, 10u);
        assert(r1.state == r2.state);
        const float expected = (r1.state & 0x8000u) != 0u ? -1.0f : 1.0f;
        assert(sign == expected);
        if (sign > 0.0f) {
            ++positives;
        } else {
            ++negatives;
        }
    }
    assert(positives > 0 && negatives > 0);

    // Direct bit-exact check for abs_float (including -0.0f, subnormal, -inf, NaNs).
    auto float_bits = [](float f) {
        std::uint32_t bits = 0u;
        std::memcpy(&bits, &f, sizeof(bits));
        return bits;
    };
    auto from_bits = [](std::uint32_t bits) {
        float f = 0.0f;
        std::memcpy(&f, &bits, sizeof(f));
        return f;
    };

    assert(float_bits(abs_float(0.0f)) == 0x00000000u);
    assert(float_bits(abs_float(-0.0f)) == 0x00000000u);
    assert(abs_float(3.5f) == 3.5f);
    assert(abs_float(-3.5f) == 3.5f);
    // Negative smallest subnormal -> positive smallest subnormal.
    assert(float_bits(abs_float(from_bits(0x80000001u))) == 0x00000001u);
    // Negative infinity -> positive infinity.
    assert(float_bits(abs_float(from_bits(0xff800000u))) == 0x7f800000u);
    // Negative quiet NaN clears sign bit while preserving payload.
    assert(float_bits(abs_float(from_bits(0xffc12345u))) == 0x7fc12345u);
    // Negative signaling NaN quietens via cvtps2pd/cvtpd2ps and clears sign bit.
    assert(float_bits(abs_float(from_bits(0xff812345u))) == 0x7fc12345u);
}

void test_float_math_bridges() {
    auto float_bits = [](float f) {
        std::uint32_t bits = 0u;
        std::memcpy(&bits, &f, sizeof(bits));
        return bits;
    };
    auto float_from_bits = [](std::uint32_t bits) {
        float f = 0.0f;
        std::memcpy(&f, &bits, sizeof(f));
        return f;
    };
    auto double_bits = [](double d) {
        std::uint64_t bits = 0u;
        std::memcpy(&bits, &d, sizeof(bits));
        return bits;
    };
    auto double_from_bits = [](std::uint64_t bits) {
        double d = 0.0;
        std::memcpy(&d, &bits, sizeof(d));
        return d;
    };

    struct UnaryTrace {
        int calls = 0;
        std::uint64_t seen_bits = 0u;
        std::uint64_t response_bits = 0u;
    };
    auto unary_cb = [](double v, void* ud) -> double {
        auto* t = static_cast<UnaryTrace*>(ud);
        ++t->calls;
        std::memcpy(&t->seen_bits, &v, sizeof(v));
        double out = 0.0;
        std::memcpy(&out, &t->response_bits, sizeof(out));
        return out;
    };

    struct BinaryTrace {
        int calls = 0;
        std::uint64_t seen_base_bits = 0u;
        std::uint64_t seen_exp_bits = 0u;
        std::uint64_t response_bits = 0u;
    };
    auto binary_cb = [](double b, double e, void* ud) -> double {
        auto* t = static_cast<BinaryTrace*>(ud);
        ++t->calls;
        std::memcpy(&t->seen_base_bits, &b, sizeof(b));
        std::memcpy(&t->seen_exp_bits, &e, sizeof(e));
        double out = 0.0;
        std::memcpy(&out, &t->response_bits, sizeof(out));
        return out;
    };

    // Verify exact float->double promotion and double->float narrowing for all
    // three unary bridges (cos, sin, sqrt) with controlled hooks, including
    // signed zero, subnormal, infinity, quiet NaN, and signaling NaN quietening.
    const std::uint32_t sample_inputs[] = {
        0x00000000u, 0x80000000u, 0x3f800000u, 0xbf800000u,
        0x00000001u, 0x80000001u, 0x7f7fffffu, 0x7f800000u,
        0xff800000u, 0x7fc12345u, 0x7f812345u,
    };
    const std::uint64_t sample_outputs[] = {
        0x0000000000000000ull, 0x8000000000000000ull,
        0x3ff0000000000000ull, 0xbfe0000000000000ull,
        0x3ff0000010000000ull, 0x47f0000000000000ull,
        0x7ff0000000000000ull, 0xfff0000000000000ull,
        0x7ff8123456789abcull,
    };

    for (std::uint32_t in_bits : sample_inputs) {
        const float in_val = float_from_bits(in_bits);
        const std::uint64_t expected_widened = double_bits(static_cast<double>(in_val));
        for (std::uint64_t out_bits : sample_outputs) {
            const std::uint32_t expected_narrowed =
                float_bits(static_cast<float>(double_from_bits(out_bits)));

            UnaryTrace t_cos{0, 0u, out_bits};
            const float r_cos = float_cos_precise_bridge(in_val, FloatUnaryMathHooks{unary_cb, &t_cos});
            assert(t_cos.calls == 1);
            assert(t_cos.seen_bits == expected_widened);
            assert(float_bits(r_cos) == expected_narrowed);

            UnaryTrace t_sin{0, 0u, out_bits};
            const float r_sin = float_sin_precise_bridge(in_val, FloatUnaryMathHooks{unary_cb, &t_sin});
            assert(t_sin.calls == 1);
            assert(t_sin.seen_bits == expected_widened);
            assert(float_bits(r_sin) == expected_narrowed);

            UnaryTrace t_sqrt{0, 0u, out_bits};
            const float r_sqrt = sqrt_float_bridge(in_val, FloatUnaryMathHooks{unary_cb, &t_sqrt});
            assert(t_sqrt.calls == 1);
            assert(t_sqrt.seen_bits == expected_widened);
            assert(float_bits(r_sqrt) == expected_narrowed);
        }
    }

    // Verify float_pow_precise_bridge argument ordering and promotion/narrowing.
    {
        BinaryTrace t_pow{0, 0u, 0u, 0x4020000000000000ull}; // 8.0
        const float base = float_from_bits(0x40000000u); // 2.0f
        const float expv = float_from_bits(0x40400000u); // 3.0f
        const float r_pow = float_pow_precise_bridge(base, expv, FloatBinaryMathHooks{binary_cb, &t_pow});
        assert(t_pow.calls == 1);
        assert(t_pow.seen_base_bits == double_bits(2.0));
        assert(t_pow.seen_exp_bits == double_bits(3.0));
        assert(r_pow == 8.0f);
    }
    for (std::uint32_t b_bits : sample_inputs) {
        const float b_val = float_from_bits(b_bits);
        const std::uint64_t expected_b = double_bits(static_cast<double>(b_val));
        for (std::uint64_t out_bits : sample_outputs) {
            const float e_val = float_from_bits(0xbf800000u); // -1.0f
            BinaryTrace t_pow{0, 0u, 0u, out_bits};
            const float r_pow = float_pow_precise_bridge(
                b_val, e_val, FloatBinaryMathHooks{binary_cb, &t_pow});
            assert(t_pow.calls == 1);
            assert(t_pow.seen_base_bits == expected_b);
            assert(t_pow.seen_exp_bits == double_bits(-1.0));
            assert(float_bits(r_pow) == float_bits(static_cast<float>(double_from_bits(out_bits))));
        }
    }

    // Verify default fallback (<cmath> double precision narrowed to float).
    assert(float_cos_precise_bridge(0.0f) == 1.0f);
    assert(float_sin_precise_bridge(0.0f) == 0.0f);
    assert(float_bits(float_sin_precise_bridge(-0.0f)) == 0x80000000u);
    assert(float_pow_precise_bridge(2.0f, 3.0f) == 8.0f);
    assert(float_pow_precise_bridge(9.0f, 0.5f) == 3.0f);
    assert(sqrt_float_bridge(9.0f) == 3.0f);
    assert(sqrt_float_bridge(0.0f) == 0.0f);
    assert(float_bits(sqrt_float_bridge(-0.0f)) == 0x80000000u);
    assert(std::isnan(sqrt_float_bridge(-1.0f)));
}

void test_random_unit_float_and_random_range_float() {
    // 1) State transition matches random_range_inclusive / random_sign_float
    //    bit-for-bit across many seeds.
    RiffRandom r_unit{0x12345678u};
    RiffRandom r_range{0x12345678u};
    RiffRandom r_ref{0x12345678u};
    for (int i = 0; i < 64; ++i) {
        const float u = random_unit_float(&r_unit);
        const float mapped = random_range_float(&r_range, -10.0f, 30.0f);
        (void)random_range_inclusive(&r_ref, 0u, 100u);
        assert(r_unit.state == r_ref.state);
        assert(r_range.state == r_ref.state);

        const std::uint32_t low16 = r_ref.state & 0xffffu;
        const float expected_unit = static_cast<float>(static_cast<double>(low16)) / 65535.0f;
        assert(u == expected_unit);
        assert(u >= 0.0f && u <= 1.0f);
        const float expected_mapped = expected_unit * (30.0f - (-10.0f)) + (-10.0f);
        assert(mapped == expected_mapped);
        assert(mapped >= -10.0f && mapped <= 30.0f);
    }

    // 2) Exact endpoint states: craft seed whose next_state has low16 == 0 and
    //    low16 == 0xffff by inverting `rotl32(state * 39 + 0x27a39e8f, 13)`.
    //    39^-1 mod 2^32 = 0x96f96f97u (39 * 0x96f96f97 = 1 mod 2^32).
    auto seed_for_next_state = [](std::uint32_t target_next) -> std::uint32_t {
        const std::uint32_t mixed = (target_next >> 13u) | (target_next << 19u);
        return (mixed - 0x27a39e8fu) * 0x96f96f97u;
    };

    {
        RiffRandom rng{seed_for_next_state(0xabcd0000u)};
        const float u = random_unit_float(&rng);
        assert(rng.state == 0xabcd0000u);
        assert(u == 0.0f);
    }
    {
        RiffRandom rng{seed_for_next_state(0x1234ffffu)};
        const float u = random_unit_float(&rng);
        assert(rng.state == 0x1234ffffu);
        assert(u == 1.0f);
    }
    {
        RiffRandom rng{seed_for_next_state(0x00000000u)};
        assert(random_range_float(&rng, 5.5f, 12.25f) == 5.5f);
    }
    {
        RiffRandom rng{seed_for_next_state(0x0000ffffu)};
        assert(random_range_float(&rng, 5.5f, 12.25f) == 12.25f);
    }
    // Reversed bounds (lower > upper) preserve exact `(upper - lower)` sign.
    {
        RiffRandom rng{seed_for_next_state(0x0000ffffu)};
        assert(random_range_float(&rng, 10.0f, 2.0f) == 2.0f);
    }
    // Equal bounds yield lower.
    {
        RiffRandom rng{0xdeadbeefu};
        assert(random_range_float(&rng, 7.25f, 7.25f) == 7.25f);
    }
}

void test_shared_leaf_helpers() {
    // shared_noop_ret and shared_noop_pop4 execute cleanly without side effects.
    shared_noop_ret();
    shared_noop_pop4();
    shared_noop_pop4(0xdeadbeefu);

    // shared_zero_return always returns 0.
    assert(shared_zero_return() == 0u);

    // shared_return_ecx returns its pointer argument unchanged, including null
    // and sentinel values without dereferencing them.
    assert(shared_return_ecx(static_cast<void*>(nullptr)) == nullptr);
    int sample = 42;
    assert(shared_return_ecx(&sample) == &sample);
    const int const_sample = 99;
    assert(shared_return_ecx(&const_sample) == &const_sample);
    auto* sentinel = reinterpret_cast<void*>(static_cast<std::uintptr_t>(0x12345678u));
    assert(shared_return_ecx(sentinel) == sentinel);
}

void test_narrow_format_variadic() {
    struct FormatTrace {
        int calls = 0;
        int order[2]{};
        char* destination = nullptr;
        std::size_t size = 0u;
        std::size_t count = 0u;
        const char* format[2]{};
        std::uint32_t args[2][3]{};
        int write_result = 0;
        int length_result = 0;
        bool writes = false;
    };

    auto hook_vsnprintf_s = [](char* dest,
                               std::size_t size,
                               std::size_t count,
                               const char* format,
                               std::va_list args,
                               void* ud) -> int {
        auto* t = static_cast<FormatTrace*>(ud);
        const int idx = t->calls++;
        t->order[idx] = 1;
        t->destination = dest;
        t->size = size;
        t->count = count;
        t->format[idx] = format;
        std::va_list cursor;
        va_copy(cursor, args);
        for (int i = 0; i < 3; ++i) {
            t->args[idx][i] = va_arg(cursor, std::uint32_t);
        }
        va_end(cursor);
        if (t->writes && dest != nullptr && size != 0u) {
            dest[0] = 'X';
            if (size > 1u) {
                dest[1] = '\0';
            }
        }
        return t->write_result;
    };
    auto hook_vscprintf = [](const char* format, std::va_list args, void* ud) -> int {
        auto* t = static_cast<FormatTrace*>(ud);
        const int idx = t->calls++;
        t->order[idx] = 2;
        t->format[idx] = format;
        std::va_list cursor;
        va_copy(cursor, args);
        for (int i = 0; i < 3; ++i) {
            t->args[idx][i] = va_arg(cursor, std::uint32_t);
        }
        va_end(cursor);
        return t->length_result;
    };

    static const char kFormat[] = "controlled %u %u %u";
    const std::size_t sizes[] = {0u, 1u, 2u, 8u, 0xffffffffu};
    const int write_results[] = {-1, -2, 0, 1, 127};
    const int length_results[] = {-1, -2, 0, 35};

    for (std::size_t sz : sizes) {
        for (int wr : write_results) {
            for (int lr : length_results) {
                for (int mode = 0; mode < 3; ++mode) {
                    char buf[12]{};
                    for (int i = 0; i < 12; ++i) {
                        buf[i] = static_cast<char>(0x40 + i);
                    }
                    char* const dest = (mode == 0) ? nullptr : (buf + 2);

                    FormatTrace trace{};
                    trace.write_result = wr;
                    trace.length_result = lr;
                    trace.writes = (mode == 2);

                    NarrowFormatHooks hooks{};
                    hooks.vsnprintf_s = hook_vsnprintf_s;
                    hooks.vscprintf = hook_vscprintf;
                    hooks.user_data = &trace;

                    const int actual = narrow_format_variadic_with_hooks(
                        hooks, dest, sz, kFormat, 0x11223344u, 0x89abcdefu, 0u);

                    const int expected_calls = (sz == 0u) ? 1 : ((wr == -1) ? 2 : 1);
                    const int expected_ret = (sz != 0u && wr != -1) ? wr : lr;
                    assert(actual == expected_ret);
                    assert(trace.calls == expected_calls);
                    assert(trace.order[0] == (sz != 0u ? 1 : 2));
                    if (expected_calls == 2) {
                        assert(trace.order[1] == 2);
                    }
                    for (int i = 0; i < expected_calls; ++i) {
                        assert(trace.format[i] == kFormat);
                        assert(trace.args[i][0] == 0x11223344u);
                        assert(trace.args[i][1] == 0x89abcdefu);
                        assert(trace.args[i][2] == 0u);
                    }
                    if (sz != 0u) {
                        assert(trace.destination == dest);
                        assert(trace.size == sz);
                        assert(trace.count == static_cast<std::size_t>(-1));
                    }
                    // Leading/trailing guards untouched.
                    assert(buf[0] == static_cast<char>(0x40));
                    assert(buf[1] == static_cast<char>(0x41));
                    assert(buf[10] == static_cast<char>(0x4a));
                    assert(buf[11] == static_cast<char>(0x4b));
                    if (mode == 2 && sz >= 2u) {
                        assert(buf[2] == 'X' && buf[3] == '\0');
                    } else if (mode == 2 && sz == 1u) {
                        assert(buf[2] == 'X' && buf[3] == static_cast<char>(0x43));
                    } else {
                        assert(buf[2] == static_cast<char>(0x42));
                    }
                }
            }
        }
    }

    // Default CRT formatting path (size == 0 measure, full fit, truncation fallback, null dest).
    assert(narrow_format_variadic(nullptr, 0u, "riff %u %s", 42u, "racer") == 13);
    assert(narrow_format_variadic(nullptr, 16u, "riff %u %s", 42u, "racer") == 13);
    char out[16]{};
    std::memset(out, 0x55, sizeof(out));
    assert(narrow_format_variadic(out, sizeof(out), "riff %u %s", 42u, "racer") == 13);
    assert(std::strcmp(out, "riff 42 racer") == 0);
    assert(out[14] == 0x55 && out[15] == 0x55);

    char small[5]{};
    assert(narrow_format_variadic(small, sizeof(small), "riff %u %s", 42u, "racer") == 13);
    assert(std::strcmp(small, "riff") == 0);
}

} // namespace

int main() {
    test_byte_range_compare();
    test_byte_range_transform_callback();
    test_byte_widen_terminated();
    test_utf16_terminated_length();
    test_record40_copy_assign();
    test_record40_range_copy();
    test_record520_range_helpers();
    test_copy_record513_range();
    test_copy_record36_range();
    test_record32_index_reference();
    test_zero_initialize_block64();
    test_record16_range_copy();
    test_initialize_four_record20();
    test_initialize_record52();
    test_record88_copy_construct();
    test_u32_vector_growth_capacity();
    test_fast_vector_ensure_one_spare();
    test_fixed_stride_pool_allocate();
    test_allocator_statistics_snapshot();
    test_dispose_three_pointer_record();
    test_recycle_record_pointer_stack();
    test_random_range_inclusive();
    test_object_flags_channel_enabled();
    test_arena_build_initial_block();
    test_arena_initialize_once();
    test_pool32_table_initialize();
    test_pool32_chain_set_bitmap();
    test_pool_block_commit();
    test_pool_string_allocate();
    test_pool_slot_release_and_roundtrip();
    test_u16_vector_reallocate();
    test_u16_vector_ensure_spare();
    test_u16_vector_append_one_and_resize();
    test_u32_allocate_and_reallocate();
    test_u32_vector_init_memmove_copy_assign_and_cleanup();
    test_record6_capacity_growth();
    test_pointer_range_has_state_six_or_seven();
    test_stream_append_u16_be();
    test_record40_vector_reallocate();
    test_record56_float44_less();
    test_nested_record_counts_and_predicates();
    test_random_sign_float_and_abs_float();
    test_float_math_bridges();
    test_random_unit_float_and_random_range_float();
    test_shared_leaf_helpers();
    test_narrow_format_variadic();
    std::printf("test-core: all 65 consolidated core routines passed\n");
    return 0;
}
