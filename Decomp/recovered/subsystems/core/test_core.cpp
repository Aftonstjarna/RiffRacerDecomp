#include "core.hpp"

#include <array>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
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
    std::printf("test-core: all 12 consolidated core routines passed\n");
    return 0;
}
