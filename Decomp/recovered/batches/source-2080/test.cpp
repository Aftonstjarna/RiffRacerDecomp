#include "impl.hpp"
#include <stdint.h>
#include <stddef.h>

// GCC regparm(3): ignored EAX, last in EDX, first in ECX, then
// caller-cleaned destination on the stack.
extern "C" SpriteRecord* __attribute__((regparm(3))) original_sprite_record_copy_range(
    unsigned, const SpriteRecord*, const SpriteRecord*, SpriteRecord*);
extern "C" int test_install_fs(void*);
extern "C" unsigned test_get_fs_head();

struct ObjectFixture {
    const SpriteReferenceTable* table;
    uint32_t base_count;
    uint32_t other;
    uint32_t adjusted_count;
    uint32_t guard;
};
static const SpriteReferenceTable table0 = {0x01234567u, 0};
static const SpriteReferenceTable table8 = {0x76543210u, 8};
static const SpriteReferenceTable table_minus8 = {0xabcdef12u, -8};
struct NegativeFixture {
    uint32_t adjusted_count;
    const SpriteReferenceTable* table;
    uint32_t guard;
};
static uint32_t fs_storage[4];
static int failures;
static void check(bool condition) { if (!condition) ++failures; }
static void fill(void* p, unsigned n, uint8_t value) {
    uint8_t* b = static_cast<uint8_t*>(p);
    for (unsigned i = 0; i < n; ++i) b[i] = value;
}
static bool equal_bytes(const void* a, const void* b, unsigned n) {
    const uint8_t* x = static_cast<const uint8_t*>(a);
    const uint8_t* y = static_cast<const uint8_t*>(b);
    for (unsigned i = 0; i < n; ++i) if (x[i] != y[i]) return false;
    return true;
}
static SpriteRecord* original(const SpriteRecord* a, const SpriteRecord* b, SpriteRecord* d) {
    SpriteRecord* result = original_sprite_record_copy_range(0, b, a, d);
    check(test_get_fs_head() == fs_storage[0]);
    return result;
}
static void setup(SpriteRecord* records, SpriteReferencedObject* a, SpriteReferencedObject* b) {
    fill(records, sizeof(SpriteRecord) * 4, 0x39);
    records[0].object = a;
    records[1].object = 0;
    records[2].object = b;
    records[3].object = a;
    for (unsigned i = 0; i < 4; ++i) {
        records[i].field04 = 0x12340000u + i;
        records[i].field08 = 0xfedc0000u + i;
        records[i].field0c = 0x80000000u + i;
        records[i].field10 = static_cast<uint8_t>(0x80u + i);
    }
}
extern "C" int test_main() {
    check(sizeof(SpriteRecord) == 20 && offsetof(SpriteRecord, field10) == 16);
    fs_storage[0] = 0x13579bdfu;
    if (test_install_fs(fs_storage) != 0) return 100;
    check(test_get_fs_head() == fs_storage[0]);
    ObjectFixture a = { &table0, 0xfffffffeu, 0x23456789u, 0x87654321u, 0xdeadbeefu };
    ObjectFixture b = { &table8, 0x11111111u, 0x22222222u, 7u, 0x33333333u };
    SpriteRecord source[4], snapshot[4], ref[6], got[6];
    setup(source, reinterpret_cast<SpriteReferencedObject*>(&a), reinterpret_cast<SpriteReferencedObject*>(&b));
    for (unsigned i = 0; i < 4; ++i) snapshot[i] = source[i];
    fill(ref, sizeof(ref), 0xa5); fill(got, sizeof(got), 0xa5);
    SpriteRecord* rr = original(source, source + 4, ref + 1);
    check(rr == ref + 5);
    check(a.base_count == 0 && b.adjusted_count == 8);
    check(a.other == 0x23456789u && a.adjusted_count == 0x87654321u && a.guard == 0xdeadbeefu);
    check(b.base_count == 0x11111111u && b.other == 0x22222222u && b.guard == 0x33333333u);
    a.base_count = 0xfffffffeu; b.adjusted_count = 7;
    SpriteRecord* cr = sprite_record_copy_range(source, source + 4, got + 1);
    check(cr == got + 5 && equal_bytes(ref, got, sizeof(ref)));
    check(a.base_count == 0 && b.adjusted_count == 8);
    check(equal_bytes(source, snapshot, sizeof(source)));
    for (unsigned i = 1; i <= 4; ++i) {
        check(ref[i].untouched[0] == 0xa5 && ref[i].untouched[1] == 0xa5 && ref[i].untouched[2] == 0xa5);
    }
    check(equal_bytes(&ref[0], &got[0], sizeof(SpriteRecord)) && equal_bytes(&ref[5], &got[5], sizeof(SpriteRecord)));
    // Empty ranges return destination unchanged, including null, and do not read source.
    check(original(0, 0, 0) == 0);
    check(sprite_record_copy_range(0, 0, 0) == 0);
    check(original(source, source, ref) == ref);
    check(sprite_record_copy_range(source, source, got) == got);
    // Null destination skips this single element and still advances by one record.
    uint32_t before_a = a.base_count;
    check(reinterpret_cast<uintptr_t>(original(source, source + 1, 0)) == 20u);
    check(reinterpret_cast<uintptr_t>(sprite_record_copy_range(source, source + 1, 0)) == 20u);
    check(a.base_count == before_a);
    // A negative displacement selects a count located before the object.
    NegativeFixture n = {0xffffffffu, &table_minus8, 0xcafebabeu};
    SpriteRecord single = source[0];
    single.object = reinterpret_cast<SpriteReferencedObject*>(&n.table);
    fill(ref, sizeof(ref), 0x5a); fill(got, sizeof(got), 0x5a);
    check(original(&single, &single + 1, ref) == ref + 1);
    check(n.adjusted_count == 0 && n.table == &table_minus8 && n.guard == 0xcafebabeu);
    n.adjusted_count = 0xffffffffu;
    n.table = &table_minus8;
    check(sprite_record_copy_range(&single, &single + 1, got) == got + 1);
    check(n.adjusted_count == 0 && n.table == &table_minus8 && n.guard == 0xcafebabeu && equal_bytes(ref, got, sizeof(ref)));
    // Exact self-copy still acquires one reference per record.
    a.base_count = 10; b.adjusted_count = 20;
    check(original(source, source + 4, source) == source + 4);
    check(a.base_count == 12 && b.adjusted_count == 21 && equal_bytes(source, snapshot, sizeof(source)));
    a.base_count = 10; b.adjusted_count = 20;
    check(sprite_record_copy_range(source, source + 4, source) == source + 4);
    check(a.base_count == 12 && b.adjusted_count == 21 && equal_bytes(source, snapshot, sizeof(source)));
    return failures ? 1 : 0;
}
