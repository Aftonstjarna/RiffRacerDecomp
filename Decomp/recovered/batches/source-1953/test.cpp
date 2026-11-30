#include "impl.hpp"
#include <stdint.h>
#include <stddef.h>

extern "C" void RESOURCE_THISCALL original_resource_slot_5c_assign_consume(ResourceOwner*, ResourceInterface*);
extern "C" int test_install_fs(void*);
extern "C" unsigned test_get_fs_head();
extern "C" void test_write(const char*, unsigned);
extern "C" void* memcpy(void* d, const void* s, size_t n) {
    unsigned char* dst = static_cast<unsigned char*>(d);
    const unsigned char* src = static_cast<const unsigned char*>(s);
    for (size_t i = 0; i < n; ++i) dst[i] = src[i];
    return d;
}
__attribute__((section(".shared_cookie"),used,aligned(4))) unsigned cookie = 0xbb40e64e;

struct Object {
    ResourceInterface iface;
    uint32_t marker;
    ResourceControl control;
    uint32_t tail;
};
struct Table { uint32_t first; int32_t adjustment; };
static const Table adjustment = {0x24681357, 8};
static ResourceOwner* active_owner;
static ResourceInterface* expected_old;
static unsigned calls, bad, log_ids[4], log_slot[4], log_count[4];
static void RESOURCE_THISCALL destroy(ResourceControl* p, unsigned flags) {
    Object* obj = reinterpret_cast<Object*>(reinterpret_cast<unsigned char*>(p) - 8);
    if (flags != 1 || calls >= 4) { ++bad; return; }
    log_ids[calls] = obj->marker;
    log_slot[calls] = active_owner->slot == expected_old ? 1 : (active_owner->slot == &obj->iface ? 2 : 3);
    log_count[calls] = p->references;
    ++calls;
}
static const ResourceControlVtable control_vtable = { destroy };
struct Snapshot { uint32_t a, b, tail_a, tail_b, calls, bad, ids[4], slots[4], counts[4], owner_bad, slot; };
static Snapshot run(bool original, unsigned old_sel, unsigned new_sel, uint32_t old_count, uint32_t new_count) {
    Object a = { {reinterpret_cast<const unsigned char*>(&adjustment)}, 11, {&control_vtable, old_count}, 0xabcddcba };
    Object b = { {reinterpret_cast<const unsigned char*>(&adjustment)}, 22, {&control_vtable, new_count}, 0x12344321 };
    ResourceOwner owner;
    for (unsigned i=0; i<sizeof(owner.unknown); ++i) owner.unknown[i] = static_cast<unsigned char>(i ^ 0xa5);
    owner.slot = old_sel == 1 ? &a.iface : old_sel == 2 ? &b.iface : 0;
    ResourceInterface* incoming = new_sel == 1 ? &a.iface : new_sel == 2 ? &b.iface : 0;
    active_owner = &owner; expected_old = owner.slot;
    calls = bad = 0;
    for (unsigned i=0;i<4;++i) log_ids[i]=log_slot[i]=log_count[i]=0;
    if (original) original_resource_slot_5c_assign_consume(&owner, incoming);
    else owner.assign_consume(incoming);
    Snapshot s = {};
    s.a=a.control.references; s.b=b.control.references; s.tail_a=a.tail; s.tail_b=b.tail;
    s.calls=calls; s.bad=bad;
    for (unsigned i=0;i<4;++i) { s.ids[i]=log_ids[i]; s.slots[i]=log_slot[i]; s.counts[i]=log_count[i]; }
    for (unsigned i=0;i<sizeof(owner.unknown);++i) if(owner.unknown[i] != static_cast<unsigned char>(i ^ 0xa5)) ++s.owner_bad;
    s.slot=owner.slot == &a.iface ? 1 : owner.slot == &b.iface ? 2 : owner.slot == 0 ? 0 : 99;
    if (a.iface.adjustment_table != reinterpret_cast<const unsigned char*>(&adjustment) || b.iface.adjustment_table != reinterpret_cast<const unsigned char*>(&adjustment) || a.marker != 11 || b.marker != 22 || a.control.vtable != &control_vtable || b.control.vtable != &control_vtable) ++s.owner_bad;
    return s;
}
static bool equal(const Snapshot& a, const Snapshot& b) {
    const unsigned char* x = reinterpret_cast<const unsigned char*>(&a);
    const unsigned char* y = reinterpret_cast<const unsigned char*>(&b);
    for (unsigned i=0;i<sizeof(a);++i) if(x[i]!=y[i]) return false;
    return true;
}
extern "C" int test_main() {
    unsigned fs[4] = {0x13579bdf, 1, 2, 3};
    if (test_install_fs(fs) != 0 || test_get_fs_head() != fs[0]) return 1;
    const uint32_t counts[] = {0, 1, 2, 0xffffffffu};
    for (unsigned old_sel=0; old_sel<3; ++old_sel)
      for (unsigned new_sel=0; new_sel<3; ++new_sel)
        for (unsigned i=0;i<4;++i) for (unsigned j=0;j<4;++j) {
            Snapshot a=run(true,old_sel,new_sel,counts[i],counts[j]);
            if (test_get_fs_head()!=fs[0]) return 2;
            Snapshot b=run(false,old_sel,new_sel,counts[i],counts[j]);
            if (!equal(a,b) || a.bad || a.owner_bad) return 3;
        }
    if (fs[1]!=1 || fs[2]!=2 || fs[3]!=3) return 4;
    static const char msg[]="PASS: resource slot assignment, consumption and FS restoration\n";
    test_write(msg,sizeof(msg)-1);
    return 0;
}
