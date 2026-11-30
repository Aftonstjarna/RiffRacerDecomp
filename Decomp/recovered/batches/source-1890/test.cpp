#include "impl.hpp"
#include <stddef.h>
extern "C" WideString* __attribute__((thiscall)) original_wide_assign(WideString*, WideString*);
extern "C" int test_install_fs(void*);
extern "C" unsigned test_get_fs_head();
extern "C" void test_write(const char*, unsigned);

__attribute__((section(".shared_iat"),used,aligned(4))) unsigned char shared_iat[4096];
static unsigned fs_storage[16];
static unsigned fs_head;
static unsigned deletes, moves, move_bytes;
static void* deleted;
static WideString* observed_dest;
static unsigned callback_error;
static uint16_t* moved_from_heap;

static void delete_callback(void* p) {
    ++deletes;
    deleted = p;
    if (observed_dest && (observed_dest->capacity < 8 || observed_dest->storage.heap_text != p))
        callback_error = 1;
}
void wide_string_delete(void* p) { delete_callback(p); }
static void* move_callback(void* d, const void* s, unsigned n) {
    ++moves;
    move_bytes = n;
    if (deletes != (moved_from_heap != 0)) callback_error = 3;
    if (observed_dest && (observed_dest->capacity != 7 || observed_dest->length != 0 || observed_dest->storage.inline_text[0] != 0))
        callback_error = 2;
    unsigned char* dst = static_cast<unsigned char*>(d);
    const unsigned char* src = static_cast<const unsigned char*>(s);
    if (dst < src) for (unsigned i = 0; i < n; ++i) dst[i] = src[i];
    else if (dst > src) for (unsigned i = n; i != 0; --i) dst[i-1] = src[i-1];
    return d;
}
static void reset_calls(WideString* dest) { deletes=0; moves=0; move_bytes=0; deleted=0; observed_dest=dest; callback_error=0; }
static void fill(void* p, unsigned n, unsigned char seed) {
    unsigned char* b=static_cast<unsigned char*>(p);
    for(unsigned i=0;i<n;++i) b[i]=static_cast<unsigned char>(seed+i*13u);
}
static bool eq(const void* a,const void* b,unsigned n) {
    const unsigned char *x=static_cast<const unsigned char*>(a), *y=static_cast<const unsigned char*>(b);
    for(unsigned i=0;i<n;++i) if(x[i]!=y[i]) return false;
    return true;
}
struct Guarded { unsigned before[2]; WideString s; unsigned after[2]; };
static int one(unsigned destcap,unsigned srccap,unsigned len) {
    Guarded a,b,x,y,expected_dest,expected_src;
    uint16_t dest_heap[32], src_heap[32];
    fill(&a,sizeof a,0x19); fill(&x,sizeof x,0x83);
    fill(dest_heap,sizeof dest_heap,0x24); fill(src_heap,sizeof src_heap,0x39);
    a.s.capacity=destcap; a.s.length=3;
    if(destcap>=8) a.s.storage.heap_text=dest_heap;
    x.s.capacity=srccap; x.s.length=len;
    if(srccap>=8) x.s.storage.heap_text=src_heap;
    else if(len!=0xffffffffu) {
        for(unsigned i=0;i<len;++i) x.s.storage.inline_text[i]=static_cast<uint16_t>(0x3100u+i);
        x.s.storage.inline_text[len]=0;
    }
    b=a; y=x; expected_dest=a; expected_src=x;
    expected_dest.s.capacity=7; expected_dest.s.length=0; expected_dest.s.storage.inline_text[0]=0;
    if(srccap<8) {
        if(len!=0xffffffffu) for(unsigned i=0;i<=len;++i) expected_dest.s.storage.inline_text[i]=x.s.storage.inline_text[i];
    } else {
        expected_dest.s.storage.heap_text=src_heap;
        expected_src.s.storage.heap_text=0;
    }
    expected_dest.s.length=len; expected_dest.s.capacity=srccap;
    expected_src.s.length=0; expected_src.s.capacity=7; expected_src.s.storage.inline_text[0]=0;
    uint16_t dest_before[32],src_before[32];
    for(unsigned i=0;i<32;++i) { dest_before[i]=dest_heap[i]; src_before[i]=src_heap[i]; }
    moved_from_heap = destcap >= 8 ? dest_heap : 0;
    reset_calls(&a.s);
    if(a.s.move_assign(&x.s)!=&a.s) return 1;
    if(deletes!=(destcap>=8) || deleted!=(destcap>=8 ? dest_heap : 0) || callback_error) return 2;
    if(!eq(&a,&expected_dest,sizeof a)||!eq(&x,&expected_src,sizeof x)) return 3;
    reset_calls(&b.s);
    if(original_wide_assign(&b.s,&y.s)!=&b.s) return 4;
    if(test_get_fs_head()!=fs_head) return 5;
    if(deletes!=(destcap>=8) || deleted!=(destcap>=8 ? dest_heap : 0) || callback_error) return 6;
    if(moves!=(srccap<8 && len!=0xffffffffu) || (moves && move_bytes!=(len+1u)*2u)) return 7;
    if(!eq(&a,&b,sizeof a)||!eq(&x,&y,sizeof x)) return 8;
    if(!eq(dest_heap,dest_before,sizeof dest_heap)||!eq(src_heap,src_before,sizeof src_heap)) return 9;
    return 0;
}
static int self(unsigned cap,unsigned len) {
    Guarded a,b,before; uint16_t heap[32];
    fill(&a,sizeof a,0x50); fill(heap,sizeof heap,0x90);
    a.s.capacity=cap; a.s.length=len;
    if(cap>=8) a.s.storage.heap_text=heap;
    b=a; before=a;
    reset_calls(&a.s);
    if(a.s.move_assign(&a.s)!=&a.s || deletes || moves || callback_error) return 11;
    reset_calls(&b.s);
    if(original_wide_assign(&b.s,&b.s)!=&b.s || deletes || moves || callback_error) return 12;
    if(test_get_fs_head()!=fs_head) return 13;
    if(!eq(&a,&before,sizeof a)||!eq(&b,&before,sizeof b)) return 14;
    return 0;
}
extern "C" int test_main() {
    static_assert(sizeof(WideString)==24,"x86 layout");
    static_assert(offsetof(WideString,length)==16,"length offset");
    static_assert(offsetof(WideString,capacity)==20,"capacity offset");
    *reinterpret_cast<void (**)(void*)>(shared_iat+0x4b0)=delete_callback;
    *reinterpret_cast<void* (**)(void*,const void*,unsigned)>(shared_iat+0x4a4)=move_callback;
    fs_storage[0]=0xabcdef01u;
    if(test_install_fs(fs_storage)!=0) return 15;
    fs_head=test_get_fs_head();
    if(fs_head!=fs_storage[0]) return 16;
    const unsigned caps[]={0,1,6,7,8,9,31,0xffffffffu};
    for(unsigned d=0;d<8;++d) for(unsigned s=0;s<8;++s) {
        if(caps[s]<8) {
            for(unsigned n=0;n<=caps[s];++n) { int e=one(caps[d],caps[s],n); if(e) return e; }
            int e=one(caps[d],caps[s],0xffffffffu); if(e) return e;
        } else {
            const unsigned lengths[]={0,1,7,8,15,31,0xffffffffu};
            for(unsigned n=0;n<7;++n) { int e=one(caps[d],caps[s],lengths[n]); if(e) return e; }
        }
    }
    for(unsigned c=0;c<8;++c) for(unsigned n=0;n<9;++n) { int e=self(caps[c],n); if(e) return e; }
    test_write("wide-assign differential checks passed\n",39);
    return 0;
}
