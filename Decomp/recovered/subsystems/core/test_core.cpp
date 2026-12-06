#include "core.hpp"

#include <array>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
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
    std::printf("test-core: all 24 consolidated core routines passed\n");
    return 0;
}
