#include "impl.hpp"
#include <stddef.h>

extern "C" int32_t __attribute__((fastcall)) original_archive_read_le16(ArchiveReader*, uint32_t*);
// ECX and EDX carry the first two arguments; the single stack argument is
// caller-cleaned, as shown by the original helper's ret and its callers.
extern "C" int32_t __attribute__((fastcall)) original_archive_buffered_read(ArchiveReader*, uint8_t*, int32_t);
extern "C" int test_install_fs(void*);
extern "C" unsigned test_get_fs_head();
extern "C" void test_write(const char*, unsigned);

extern "C" void* memcpy(void* d, const void* s, unsigned n) {
    uint8_t* a = static_cast<uint8_t*>(d); const uint8_t* b = static_cast<const uint8_t*>(s);
    for (unsigned i=0; i<n; ++i) a[i]=b[i];
    return d;
}
extern "C" void* memset(void* d, int c, unsigned n) {
    uint8_t* a=static_cast<uint8_t*>(d); for(unsigned i=0;i<n;++i) a[i]=static_cast<uint8_t>(c); return d;
}
typedef void* (*Copy)(void*, const void*, unsigned);
static unsigned copy_calls;
static void* copy_cb(void* d,const void* s,unsigned n) { ++copy_calls; return memcpy(d,s,n); }
Copy copy_iat __attribute__((section(".test_iat"),used,aligned(4))) = copy_cb;
// memcpy-import's required dedicated slot overlaps all authorized IAT regions.
// Thus the audited fixture permits buffered-only differential cases here.



// The adapter is test-only. In a port this operation is supplied by the
// archive subsystem. Executing the same accepted helper for both sides keeps
// the differential test focused on the recovered two-byte wrapper.
static int script_results[2]; static uint8_t script_bytes[2]; static unsigned script_count; static unsigned fs_head_value=0x12345678;
static bool scripted; static unsigned script_bad;
int32_t ArchiveReader::read_bytes(uint8_t* destination, int32_t count) {
    if (!scripted) {
        int32_t result=original_archive_buffered_read(this, destination, count);
        if(test_get_fs_head()!=fs_head_value) ++script_bad;
        return result;
    }
    if (count != 1 || script_count >= 2) { ++script_bad; return -1; }
    unsigned i=script_count++;
    *destination=script_bytes[i];
    return script_results[i];
}
struct State {
    uint32_t handle, untouched04;
    uint32_t file_end_lo,file_end_hi;
    uint32_t last_lo,last_hi;
    uint8_t* data;
    uint32_t untouched1c;
    uint32_t window_lo,window_hi,window_end_lo,window_end_hi;
    uint32_t pos_lo,pos_hi;
    uint8_t* pending_data;
    uint32_t pending_handle;
    uint32_t overlapped[4];
    uint32_t event;
    uint32_t untouched54;
    uint32_t pending_lo,pending_hi;
    int32_t pending_size;
    uint32_t pending;
    int32_t capacity;
};
static_assert(offsetof(State,data)==0x18,"buffer offset");
static_assert(offsetof(State,pos_lo)==0x30,"position offset");
static_assert(offsetof(State,capacity)==0x68,"capacity offset");
struct GuardState { uint32_t pre; State state; uint32_t post; };
struct GuardReader { uint32_t pre; ArchiveReader reader; uint32_t extra; uint32_t post; };
struct GuardResult { uint32_t pre, result, post; };
static unsigned fs_storage[8];
static const unsigned fs_head=0x12345678;
static unsigned failures;
static void check(bool ok) { if(!ok) ++failures; }
static bool same(const void* a,const void* b,unsigned n) {
    const uint8_t* x=static_cast<const uint8_t*>(a); const uint8_t* y=static_cast<const uint8_t*>(b);
    for(unsigned i=0;i<n;++i) if(x[i]!=y[i]) return false;
    return true;
}
static void init(GuardState& s,GuardReader& r,uint8_t* data,unsigned begin,unsigned end,unsigned pos,unsigned cap,unsigned file_end) {
    memset(&s,0xa5,sizeof s); memset(&r,0x5a,sizeof r);
    s.state.data=data; s.state.file_end_lo=file_end; s.state.file_end_hi=0;
    s.state.window_lo=begin; s.state.window_hi=0; s.state.window_end_lo=end; s.state.window_end_hi=0;
    s.state.pos_lo=pos; s.state.pos_hi=0; s.state.pending=0; s.state.capacity=cap;
    r.reader.state=&s.state;
}
static void run_case(unsigned begin,unsigned end,unsigned pos,unsigned cap,unsigned file_end,uint8_t a,uint8_t b,uint32_t expected,unsigned expected_copies) {
    uint8_t data[12],before[12]; memset(data,0x9c,sizeof data); data[2]=a; data[3]=b; memcpy(before,data,sizeof data);
    GuardState x,y; GuardReader rx,ry; GuardResult ox={0x13579bdf,0xeeeeeeee,0x2468ace0},oy=ox;
    init(x,rx,data+2,begin,end,pos,cap,file_end); init(y,ry,data+2,begin,end,pos,cap,file_end);
    copy_calls=0;
    int32_t ar=original_archive_read_le16(&rx.reader,&ox.result);
    check(test_get_fs_head()==fs_head); unsigned copies_a=copy_calls;
    copy_calls=0;
    int32_t br=archive_read_le16(&ry.reader,&oy.result);
    check(test_get_fs_head()==fs_head);
    check(ar==0 && br==0 && ox.result==expected && same(&ox,&oy,sizeof ox));
    check(same(&x,&y,sizeof x) && same(data,before,sizeof data));
    check(rx.pre==ry.pre && rx.extra==ry.extra && rx.post==ry.post && rx.reader.state==&x.state && ry.reader.state==&y.state);
    check(script_bad==0);
    check(copies_a==expected_copies && copy_calls==copies_a);
}

// Scripted dependency cases cover arbitrary helper results and prove ordered,
// unconditional calls, including failure followed by success. These use a
// separate portable model because the actual helper controls its own returns.
extern "C" int test_main() {
    fs_storage[0]=fs_head;
    if(test_install_fs(fs_storage)!=0 || test_get_fs_head()!=fs_head) return 1;
    // Entirely buffered, including high-bit values, zeros and a nonzero base.
    run_case(0,4,0,4,4,0x34,0x12,0x1234,2);
    run_case(0,4,0,4,4,0xff,0x80,0x80ff,2);
    run_case(0,4,0,4,4,0,0,0,2);
    run_case(7,11,7,4,11,0x80,0xff,0xff80,2);
    run_case(0,4,0,2,4,0x71,0x82,0x8271,2);
    for(unsigned i=0;i<256;++i)
        run_case(0,4,0,4,4,static_cast<uint8_t>(i),static_cast<uint8_t>(255-i),
                 i+((255-i)<<8),2);
    scripted=true;
    ArchiveReader reader; reader.state=0;
    const int values[]={-1,0,1,2};
    for(unsigned i=0;i<4;++i) for(unsigned j=0;j<4;++j) {
        script_results[0]=values[i]; script_results[1]=values[j];
        script_bytes[0]=0x8e; script_bytes[1]=0xf1; script_count=script_bad=0;
        GuardResult r={0x1234,0xffffffff,0x5678};
        int status=archive_read_le16(&reader,&r.result);
        uint32_t expected=(values[i]==1 ? 0x8eu:0u) + (values[j]==1 ? 0xf100u:0u);
        check(status==0 && r.result==expected && r.pre==0x1234 && r.post==0x5678);
        check(script_count==2 && script_bad==0);
    }
    if(failures) { test_write("archive le16 failed\n",20); return 1; }
    test_write("archive le16 passed\n",20); return 0;
}
