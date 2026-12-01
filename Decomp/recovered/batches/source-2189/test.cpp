#include "impl.hpp"
#include <stddef.h>
#include <stdint.h>
using namespace riff;
extern "C" void __attribute__((thiscall)) original_ui_update_layout(Layout*);
extern "C" int test_install_fs(void*);
extern "C" unsigned test_get_fs_head();
extern "C" unsigned test_get_mxcsr();
extern "C" void test_set_mxcsr(unsigned);
extern "C" {
__attribute__((section(".shared_cookie"),used,aligned(4))) uint32_t cookie;
// Locally placed only by the evidence-only linker. No trusted mapping is
// promised for these two sections; their addresses are checked before use.
__attribute__((section(".anchor_dispatch"),used,aligned(4))) const uint32_t anchor_dispatch[9] = {
    0x4490f6, 0x449056, 0x44906a, 0x44907e, 0x449092,
    0x4490a6, 0x4490ba, 0x4490ce, 0x4490e2
};
__attribute__((section(".sign_mask"),used,aligned(16))) const uint32_t sign_mask[4] = {
    0x80000000u,0x80000000u,0x80000000u,0x80000000u
};
__attribute__((section(".shared_iat"),used,aligned(4))) unsigned char shared_iat[4096];
}
typedef double Lanes __attribute__((vector_size(16)));
static unsigned cos_calls, sin_calls;
static double cos_input, sin_input;
static double cos_response, sin_response;
static double controlled_cos(double v) { ++cos_calls; cos_input=v; return cos_response; }
static double controlled_sin(double v) { ++sin_calls; sin_input=v; return sin_response; }
extern "C" __attribute__((noinline,force_align_arg_pointer)) Lanes cos_oracle(Lanes v) { Lanes r={controlled_cos(v[0]),0}; return r; }
extern "C" __attribute__((noinline,force_align_arg_pointer)) Lanes sin_oracle(Lanes v) { Lanes r={controlled_sin(v[0]),0}; return r; }
namespace riff {
float layout_cos(float x) { return static_cast<float>(controlled_cos(static_cast<double>(x))); }
float layout_sin(float x) { return static_cast<float>(controlled_sin(static_cast<double>(x))); }
}
static void fill(void* p, unsigned n, unsigned char v) { unsigned char* b=static_cast<unsigned char*>(p); for (unsigned i=0;i<n;++i) b[i]=v; }
static bool same(const void* a, const void* b, unsigned n) { const unsigned char* x=static_cast<const unsigned char*>(a); const unsigned char* y=static_cast<const unsigned char*>(b); for (unsigned i=0;i<n;++i) if(x[i]!=y[i]) return false; return true; }
static float from_bits(uint32_t u) { union { uint32_t u; float f; } x; x.u=u; return x.f; }
struct RefBase { void** vtable; uint32_t count; };
struct VisualBox { Visual visual; RefBase refs; uint32_t guard; };
struct Child { Layout layout; uint32_t calls; uint32_t marker; };
static void* visual_table[2];
static void* ref_table[1];
static void* child_table[30];
static unsigned destroyed;
extern "C" void __attribute__((thiscall)) destroy_ref(void*, unsigned) { ++destroyed; }
extern "C" void __attribute__((thiscall)) update_child(Layout* p) { Child* c=reinterpret_cast<Child*>(p); ++c->calls; c->marker ^= 0x12345678u; }
struct Scenario {
    Layout layout, parent, grandparent;
    VisualBox visuals[3];
    VisualEntry entries[4];
    Child children[2];
    Layout* child_ptrs[2];
};
static void setup(Scenario& s, unsigned variant) {
    fill(&s,sizeof(s),0x5a);
    s.layout.parent=0;
    s.layout.x=variant & 1 ? -7.25f : 4.5f;
    s.layout.y=variant & 1 ? 2.0f : -3.75f;
    s.layout.result_x=111; s.layout.result_y=-112;
    s.layout.width=13.0f; s.layout.height=-8.0f;
    s.layout.anchor=variant & 2 ? 0xffffffffu : 9u;
    s.layout.flags=variant & 4 ? 0x400u : 0;
    s.layout.visuals_begin=s.entries; s.layout.visuals_end=s.entries+4;
    s.layout.children_begin=s.child_ptrs; s.layout.children_end=s.child_ptrs+2;
    for (unsigned i=0;i<3;++i) {
        s.visuals[i].visual.vtable=visual_table;
        s.visuals[i].visual.x=i==0 ? s.layout.x+1.25f : -99.0f;
        s.visuals[i].visual.y=i==0 ? s.layout.y-2.5f : 99.0f;
        s.visuals[i].visual.flags=i==1 ? 0x80u : 0x21u;
        s.visuals[i].refs.vtable=ref_table;
        s.visuals[i].refs.count=i+1;
        s.visuals[i].guard=0xdeadbeefu;
    }
    s.entries[0].visual=&s.visuals[0].visual; s.entries[0].offset_x=1.25f; s.entries[0].offset_y=-2.5f;
    s.entries[1].visual=0; s.entries[1].offset_x=333; s.entries[1].offset_y=444;
    s.entries[2].visual=&s.visuals[1].visual; s.entries[2].offset_x=-4; s.entries[2].offset_y=6;
    s.entries[3].visual=&s.visuals[2].visual; s.entries[3].offset_x=0; s.entries[3].offset_y=0;
    for (unsigned i=0;i<2;++i) { s.children[i].layout.vtable=child_table; s.children[i].calls=0; s.children[i].marker=0x1234+i; s.child_ptrs[i]=&s.children[i].layout; }
    if (variant & 8) { s.visuals[0].visual.x=from_bits(0x7fc12345u); }
    if (variant & 16) { s.layout.x=from_bits(0x80000000u); s.layout.y=from_bits(0x7fc01234u); }
    if (variant & 32) { s.visuals[0].refs.count=0; }
    if (variant & 0x1000) { s.visuals[0].visual.y=from_bits(0x7fc12345u); }
    if (variant & 0x2000) { s.layout.visuals_end=s.layout.visuals_begin; s.layout.children_end=s.layout.children_begin; }
}
static int compare(const Scenario& a, const Scenario& b) {
    Layout la=a.layout, lb=b.layout;
    la.parent=lb.parent=0; la.visuals_begin=lb.visuals_begin=0; la.visuals_end=lb.visuals_end=0;
    la.children_begin=lb.children_begin=0; la.children_end=lb.children_end=0;
    if (!same(&la,&lb,sizeof(la))) return 1;
    if (!same(a.visuals,b.visuals,sizeof(a.visuals))) return 2;
    if (!same(a.children,b.children,sizeof(a.children))) return 3;
    Layout pa=a.parent, pb=b.parent; pa.parent=pb.parent=0;
    if (!same(&pa,&pb,sizeof(pa)) || !same(&a.grandparent,&b.grandparent,sizeof(a.grandparent))) return 4;
    for (unsigned i=0;i<4;++i) {
        VisualEntry ea=a.entries[i], eb=b.entries[i]; ea.visual=eb.visual=0;
        if (!same(&ea,&eb,sizeof(ea))) return 5;
    }
    return 0;
}
static int check(unsigned variant, unsigned fs_head, bool table_mapped, bool mask_mapped) {
    Scenario a,b; setup(a,variant); setup(b,variant);
    if ((variant & 64) && (mask_mapped || (variant & 0x400))) {
        a.layout.parent=&a.parent; b.layout.parent=&b.parent;
        a.parent.parent=(variant & 0x400) ? 0 : &a.grandparent; b.parent.parent=(variant & 0x400) ? 0 : &b.grandparent;
        a.parent.x=b.parent.x=1; a.parent.y=b.parent.y=2;
        a.parent.result_x=b.parent.result_x=10; a.parent.result_y=b.parent.result_y=-6;
        a.parent.width=b.parent.width=5; a.parent.height=b.parent.height=9;
        a.parent.anchor=b.parent.anchor=table_mapped ? ((variant>>7)%9) : 9;
        a.parent.scale_x=b.parent.scale_x=1.25f; a.parent.scale_y=b.parent.scale_y=-0.5f;
        a.parent.rotation=b.parent.rotation=0.625f;
        a.grandparent.scale_x=b.grandparent.scale_x=0.75f; a.grandparent.scale_y=b.grandparent.scale_y=2;
        a.grandparent.rotation=b.grandparent.rotation=-0.25f;
    }
    if (table_mapped) a.layout.anchor=b.layout.anchor=(variant>>7)%9;
    cos_response=0.75; sin_response=-0.25;
    cos_calls=sin_calls=destroyed=0; cos_input=sin_input=0;
    unsigned saved=test_get_mxcsr(); test_set_mxcsr(0x1f80);
    a.layout.update_layout();
    unsigned cc=cos_calls, sc=sin_calls, dc=destroyed; double ci=cos_input, si=sin_input;
    unsigned flags=test_get_mxcsr();
    cos_calls=sin_calls=destroyed=0; cos_input=sin_input=0; test_set_mxcsr(0x1f80);
    original_ui_update_layout(&b.layout);
    unsigned original_flags=test_get_mxcsr(); test_set_mxcsr(saved);
    if (test_get_fs_head()!=fs_head) return 1;
    if (cc!=cos_calls || sc!=sin_calls || dc!=destroyed || ci!=cos_input || si!=sin_input) return 2;
    if (flags!=original_flags) return 3;
    int difference=compare(a,b); if (difference) return 4+difference;
    if ((a.layout.parent != (b.layout.parent ? &a.parent : 0)) ||
        a.layout.visuals_begin!=a.entries || b.layout.visuals_begin!=b.entries ||
        a.layout.visuals_end!=a.entries+((variant & 0x2000) ? 0 : 4) ||
        b.layout.visuals_end!=b.entries+((variant & 0x2000) ? 0 : 4) ||
        a.layout.children_begin!=a.child_ptrs || b.layout.children_begin!=b.child_ptrs ||
        a.layout.children_end!=a.child_ptrs+((variant & 0x2000) ? 0 : 2) ||
        b.layout.children_end!=b.child_ptrs+((variant & 0x2000) ? 0 : 2)) return 10;
    for (unsigned i=0;i<4;++i) {
        Visual* av=i==1 ? 0 : &a.visuals[i==0 ? 0 : i-1].visual;
        Visual* bv=i==1 ? 0 : &b.visuals[i==0 ? 0 : i-1].visual;
        if (a.entries[i].visual!=av || b.entries[i].visual!=bv) return 11;
    }
    for (unsigned i=0;i<2;++i) if(a.child_ptrs[i]!=&a.children[i].layout || b.child_ptrs[i]!=&b.children[i].layout) return 12;
    return 0;
}
extern "C" int test_main() {
    if (sizeof(void*)!=4 || offsetof(Layout,parent)!=0x18 || offsetof(Layout,flags)!=0x174 ||
        offsetof(Layout,children_begin)!=0x178 || offsetof(Layout,visuals_begin)!=0x184 ||
        offsetof(Visual,flags)!=0x170 || offsetof(VisualBox,refs)!=0x174 || sizeof(VisualEntry)!=0x14) return 1;
    uint32_t fs[8]={0x31415926u}; if(test_install_fs(fs)!=0 || test_get_fs_head()!=fs[0]) return 2;
    cookie=0x9e3779b9u;
    visual_table[1]=reinterpret_cast<void*>(static_cast<uintptr_t>(offsetof(VisualBox,refs)));
    ref_table[0]=reinterpret_cast<void*>(destroy_ref); child_table[0x74/4]=reinterpret_cast<void*>(update_child);
    *reinterpret_cast<void**>(&shared_iat[0x42c])=reinterpret_cast<void*>(cos_oracle);
    *reinterpret_cast<void**>(&shared_iat[0x420])=reinterpret_cast<void*>(sin_oracle);
    volatile const void* table_address=anchor_dispatch;
    volatile const void* mask_address=sign_mask;
    bool table_mapped=reinterpret_cast<uintptr_t>(table_address)==0x44910c;
    bool mask_mapped=reinterpret_cast<uintptr_t>(mask_address)==0xa071e0;
    for (unsigned i=0;i<64;++i) {
        int r=check(i,fs[0],false,false); if(r) return 10+r;
        r=check(i | 0x1000,fs[0],false,false); if(r) return 30+r;
        r=check(i | 0x2000,fs[0],false,false); if(r) return 40+r;
        r=check(i | 0x400 | 64 | 4,fs[0],false,false); if(r) return 50+r;
    }
    if (table_mapped && mask_mapped) for (unsigned i=0;i<9;++i) for(unsigned j=0;j<64;++j) {
        int r=check(64 | (i<<7) | j,fs[0],true,true); if(r) return 20+r;
    }
    return 0;
}
extern "C" void* memcpy(void* dst, const void* src, unsigned n) { unsigned char* d=static_cast<unsigned char*>(dst); const unsigned char* s=static_cast<const unsigned char*>(src); for(unsigned i=0;i<n;++i) d[i]=s[i]; return dst; }
