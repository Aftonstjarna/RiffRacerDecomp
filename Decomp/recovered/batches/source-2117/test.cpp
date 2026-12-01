#include "impl.hpp"
#include <stddef.h>

extern "C" int32_t __attribute__((fastcall)) original_archive_read_le32(ArchiveReader*, uint32_t*);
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
static int script_results[4]; static uint8_t script_bytes[4]; static unsigned script_count; static unsigned fs_head_value=0x12345678;
static bool scripted; static unsigned script_bad;
int32_t ArchiveReader::read_bytes(uint8_t* destination, int32_t count) {
    if (!scripted) {
        int32_t result=original_archive_buffered_read(this, destination, count);
        if(test_get_fs_head()!=fs_head_value) ++script_bad;
        return result;
    }
    if (count != 1 || script_count >= 4) { ++script_bad; return -1; }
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
static void run_case(unsigned begin,unsigned end,unsigned pos,unsigned cap,
                     unsigned file_end, const uint8_t* bytes, uint32_t expected) {
    uint8_t data[16], before[16]; memset(data,0x9c,sizeof data);
    for (unsigned i=0;i<4;++i) data[2+i]=bytes[i];
    memcpy(before,data,sizeof data);
    GuardState x,y; GuardReader rx,ry;
    GuardResult ox={0x13579bdf,0xeeeeeeee,0x2468ace0},oy=ox;
    init(x,rx,data+2,begin,end,pos,cap,file_end);
    init(y,ry,data+2,begin,end,pos,cap,file_end);
    GuardState expected_state=x; expected_state.state.pos_lo=pos+4;
    if (end-begin>cap) expected_state.state.window_end_lo=begin+cap;
    copy_calls=0;
    int32_t ar=original_archive_read_le32(&rx.reader,&ox.result);
    check(test_get_fs_head()==fs_head); unsigned copies_a=copy_calls;
    copy_calls=0;
    int32_t br=archive_read_le32(&ry.reader,&oy.result);
    check(test_get_fs_head()==fs_head);
    check(ar==0 && br==0 && ox.result==expected && same(&ox,&oy,sizeof ox));
    check(same(&x,&y,sizeof x) && same(&x,&expected_state,sizeof x));
    check(same(data,before,sizeof data));
    check(rx.pre==ry.pre && rx.extra==ry.extra && rx.post==ry.post &&
          rx.reader.state==&x.state && ry.reader.state==&y.state);
    check(script_bad==0 && copies_a==4 && copy_calls==4);
}

extern "C" int test_main() {
    fs_storage[0]=fs_head;
    if(test_install_fs(fs_storage)!=0 || test_get_fs_head()!=fs_head) return 1;
    uint8_t bytes[4]={0x34,0x12,0x80,0xff};
    run_case(0,8,0,8,8,bytes,0xff801234u);
    run_case(7,15,7,8,15,bytes,0xff801234u);
    run_case(0,8,0,4,8,bytes,0xff801234u);
    for(unsigned i=0;i<256;++i) {
        bytes[0]=static_cast<uint8_t>(i);
        bytes[1]=static_cast<uint8_t>(255-i);
        bytes[2]=static_cast<uint8_t>(i^0x80);
        bytes[3]=static_cast<uint8_t>(i^0x55);
        uint32_t expected=uint32_t(bytes[0]) | (uint32_t(bytes[1])<<8) |
                          (uint32_t(bytes[2])<<16) | (uint32_t(bytes[3])<<24);
        run_case(0,8,0,8,8,bytes,expected);
    }
    // Scripted helper tests exercise success/failure sequences that cannot be
    // induced on the oracle without additional overlapping OS IAT fixtures.
    scripted=true;
    ArchiveReader reader; reader.state=0;
    const int values[]={-1,0,1,2};
    const uint8_t probes[]={0x81,0xf2,0xa3,0xe4};
    for(unsigned mask=0;mask<256;++mask) {
        uint32_t expected=0;
        for(unsigned i=0;i<4;++i) {
            script_results[i]=values[(mask>>(2*i))&3];
            script_bytes[i]=probes[i];
            if(script_results[i]==1) expected |= uint32_t(probes[i])<<(8*i);
        }
        script_count=script_bad=0;
        GuardResult r={0x1234,0xffffffff,0x5678};
        int status=archive_read_le32(&reader,&r.result);
        check(status==0 && r.result==expected && r.pre==0x1234 && r.post==0x5678);
        check(script_count==4 && script_bad==0 && reader.state==0);
    }
    if(failures) { test_write("archive le32 failed\n",20); return 1; }
    test_write("archive le32 passed\n",20); return 0;
}
