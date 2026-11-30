#include "impl.hpp"
extern "C" void __attribute__((thiscall)) original_ui_owned_record_append(UiOwnedRecords *, const UiOwnedRecord *);
extern "C" int test_install_fs(void *);
extern "C" unsigned test_get_fs_head();

// Test-only growth stub relocates records; original differential cases avoid
// growth because the helper is unavailable as an accepted reference.

static uint32_t fs_storage[8];
static unsigned growth_calls;
static UiOwnedRecord *growth_storage;
static UiOwnedRecord *growth_argument;
static uint32_t table[2];
struct Object { uint32_t *table; uint32_t words[8]; };
struct Fixture { UiOwnedRecord records[4]; UiOwnedRecord outside; Object obj; };
void UiOwnedRecords::ensure_spare(UiOwnedRecord *old_end) {
    ++growth_calls; growth_argument = old_end;
    unsigned count = static_cast<unsigned>(end - begin);
    for (unsigned i=0; i<count; ++i) growth_storage[i] = begin[i];
    begin=growth_storage; end=growth_storage+count; capacity_end=growth_storage+4;
}
static void fill(void *p, unsigned n, uint8_t v) {
    uint8_t *q = static_cast<uint8_t *>(p);
    for (unsigned i=0; i<n; ++i) q[i] = static_cast<uint8_t>(v + i*13);
}
static bool equal_bytes(const void *a, const void *b, unsigned n) {
    const uint8_t *x=static_cast<const uint8_t *>(a), *y=static_cast<const uint8_t *>(b);
    for (unsigned i=0;i<n;++i) if (x[i]!=y[i]) return false;
    return true;
}
static int run_case(unsigned which, bool use_object, int displacement, uint32_t count) {
    Fixture f;
    fill(&f, sizeof f, 29);
    table[0]=0; table[1]=static_cast<uint32_t>(displacement);
    f.obj.table=table;
    uint32_t *counter = reinterpret_cast<uint32_t *>(reinterpret_cast<uint8_t *>(&f.obj)+displacement+4);
    *counter=count;
    for (unsigned i=0;i<4;++i) f.records[i].object=use_object ? &f.obj : 0;
    f.outside.object=use_object ? &f.obj : 0;
    UiOwnedRecords v = { f.records, f.records+2, f.records+4 };
    const UiOwnedRecord *source = which==0 ? &f.outside : which==1 ? &f.records[0] :
        which==2 ? &f.records[1] : which==3 ? &f.records[2] :
        reinterpret_cast<const UiOwnedRecord *>(reinterpret_cast<const uint8_t *>(&f.records[0])+1);
    // Misaligned internal inputs are rebased to the containing record; they do
    // not get dereferenced at the misaligned address.
    Fixture before=f;
    UiOwnedRecords initial=v;
    original_ui_owned_record_append(&v, source);
    if (test_get_fs_head()!=fs_storage[0]) return 1;
    Fixture oracle=f;
    UiOwnedRecords oracle_v=v;
    f=before; v=initial;
    v.append(source);
    if (!equal_bytes(&f,&oracle,sizeof f)) return 2;
    if (v.begin!=oracle_v.begin || v.end!=oracle_v.end || v.capacity_end!=oracle_v.capacity_end) return 3;
    if (v.end!=f.records+3 || v.begin!=f.records || v.capacity_end!=f.records+4) return 4;
    const UiOwnedRecord *expected = which==0 ? &before.outside :
        which==2 ? &before.records[1] : which==3 ? &before.records[2] : &before.records[0];
    if (f.records[2].object!=expected->object || f.records[2].word4!=expected->word4 ||
        f.records[2].word8!=expected->word8 || f.records[2].word12!=expected->word12 ||
        f.records[2].flag16!=expected->flag16) return 5;
    if (f.records[2].padding[0]!=before.records[2].padding[0] ||
        f.records[2].padding[1]!=before.records[2].padding[1] ||
        f.records[2].padding[2]!=before.records[2].padding[2]) return 6;
    if (*counter != count + (use_object ? 1u : 0u)) return 7;
    return 0;
}
static int test_growth_adapter() {
    UiOwnedRecord old_records[2], moved[4], external;
    fill(old_records, sizeof old_records, 5);
    fill(moved, sizeof moved, 91);
    fill(&external, sizeof external, 37);
    old_records[0].object=0; old_records[1].object=0; external.object=0;
    for (unsigned choice=0;choice<2;++choice) {
        UiOwnedRecords v={old_records,old_records+2,old_records+2};
        UiOwnedRecord expected=choice ? external : old_records[1];
        uint8_t pad[3]={moved[2].padding[0],moved[2].padding[1],moved[2].padding[2]};
        growth_calls=0; growth_storage=moved; growth_argument=0;
        v.append(choice ? &external : &old_records[1]);
        if (growth_calls!=1 || growth_argument!=old_records+2 || v.begin!=moved ||
            v.end!=moved+3 || v.capacity_end!=moved+4) return 11;
        if (moved[2].object!=expected.object || moved[2].word4!=expected.word4 ||
            moved[2].word8!=expected.word8 || moved[2].word12!=expected.word12 ||
            moved[2].flag16!=expected.flag16) return 12;
        for (unsigned i=0;i<3;++i) if (moved[2].padding[i]!=pad[i]) return 13;
    }
    return 0;
}
extern "C" int test_main() {
    fs_storage[0]=0x13579bdfu;
    if (test_install_fs(fs_storage)!=0) return 90;
    if (test_get_fs_head()!=fs_storage[0]) return 91;
    for (unsigned i=0;i<5;++i) for (unsigned obj=0;obj<2;++obj)
        for (int off=0;off<=12;off+=4) {
            int result=run_case(i,obj!=0,off,0xffffffffu);
            if (result) return result;
        }
    return test_growth_adapter();
}
