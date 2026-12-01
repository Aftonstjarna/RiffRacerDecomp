#include "impl.hpp"
#include <stddef.h>

// GCC's regparm(3) assigns EAX, EDX, ECX and leaves later arguments
// caller-cleaned. The unused first argument places the actual reader in ECX
// only if argument order is dummy, output, reader; fourth is on the stack.
extern "C" int32_t __attribute__((regparm(3))) original_archive_central_record_read(
    uint32_t, CentralRecord*, ArchiveReader*, uint32_t*);
// Buffered helper uses ECX/EDX plus a caller-clean count on the stack.
extern "C" int32_t __attribute__((regparm(3))) original_archive_buffered_read(
    uint32_t, uint8_t*, ArchiveReader*, int32_t);
extern "C" int test_install_fs(void*);
extern "C" unsigned test_get_fs_head();
extern "C" void test_write(const char*, unsigned);
extern "C" void* memcpy(void* d,const void* s,unsigned n) {
    uint8_t* a=static_cast<uint8_t*>(d); const uint8_t* b=static_cast<const uint8_t*>(s);
    for(unsigned i=0;i<n;++i) a[i]=b[i];
    return d;
}
extern "C" void* memset(void* d,int c,unsigned n) {
    uint8_t* a=static_cast<uint8_t*>(d); for(unsigned i=0;i<n;++i) a[i]=uint8_t(c); return d;
}
typedef void* (*Copy)(void*,const void*,unsigned);
static unsigned copy_calls;
static void* copy_cb(void* d,const void* s,unsigned n) { ++copy_calls; return memcpy(d,s,n); }
Copy copy_iat __attribute__((section(".test_iat"),used,aligned(4))) = copy_cb;
static unsigned fs_storage[8];
static const unsigned fs_head=0x12345678;
static unsigned failures, helper_bad;
static bool scripted;
static unsigned script_index;
static uint8_t script_bytes[46];
static int script_returns[46];
int32_t ArchiveReader::read_bytes(uint8_t* p,int32_t n) {
    if (!scripted) {
        int32_t r=original_archive_buffered_read(0,p,this,n);
        if(test_get_fs_head()!=fs_head) ++helper_bad;
        return r;
    }
    if(n!=1 || script_index>=46) { ++helper_bad; return -1; }
    unsigned i=script_index++; *p=script_bytes[i]; return script_returns[i];
}
struct FullState {
    uint32_t handle, untouched04, file_end_lo,file_end_hi, last_lo,last_hi;
    uint8_t* data; uint32_t untouched1c;
    uint32_t window_lo,window_hi,window_end_lo,window_end_hi, pos_lo,pos_hi;
    uint8_t* pending_data; uint32_t pending_handle,overlapped[4],event,untouched54;
    uint32_t pending_lo,pending_hi; int32_t pending_size; uint32_t pending; int32_t capacity;
};
static_assert(offsetof(FullState,pos_lo)==0x30,"state position");
static_assert(offsetof(FullState,capacity)==0x68,"state capacity");
static_assert(offsetof(ArchiveReader,base_low)==0x10,"reader base");
static_assert(offsetof(ArchiveReader,record_low)==0x20,"record position");
struct GuardState { uint32_t pre; FullState state; uint32_t post; };
struct GuardReader { uint32_t pre; ArchiveReader reader; uint32_t post; };
struct GuardRecord { uint32_t pre; CentralRecord record; uint32_t post; };
struct GuardOffset { uint32_t pre,value,post; };
static void check(bool v) { if(!v) ++failures; }
static bool same(const void* a,const void* b,unsigned n) {
    const uint8_t* x=static_cast<const uint8_t*>(a); const uint8_t* y=static_cast<const uint8_t*>(b);
    for(unsigned i=0;i<n;++i) if(x[i]!=y[i]) return false;
    return true;
}
static void put16(uint8_t* p,unsigned x) { p[0]=uint8_t(x); p[1]=uint8_t(x>>8); }
static void put32(uint8_t* p,uint32_t x) { for(unsigned i=0;i<4;++i) p[i]=uint8_t(x>>(8*i)); }
static uint32_t le16(const uint8_t* p) { return uint32_t(p[0])+(uint32_t(p[1])<<8); }
static uint32_t le32(const uint8_t* p) { return le16(p)+(le16(p+2)<<16); }
static void init(GuardState& s,GuardReader& r,uint8_t* data,uint32_t lo,uint32_t hi,bool cap) {
    memset(&s,0xa5,sizeof s); memset(&r,0x5a,sizeof r);
    s.state.data=data; s.state.file_end_lo=lo+80; s.state.file_end_hi=hi;
    s.state.window_lo=lo; s.state.window_hi=hi;
    s.state.window_end_lo=lo+(cap?80:64); s.state.window_end_hi=hi;
    s.state.pending=0; s.state.capacity=64;
    r.reader.state=reinterpret_cast<ArchiveState*>(&s.state);
    r.reader.base_low=lo-7; r.reader.base_high=hi-(lo<7?1:0);
    r.reader.record_low=7; r.reader.record_high=0;
}
static void run_case(unsigned seed,bool valid,unsigned nulls,uint32_t lo,uint32_t hi,bool cap) {
    uint8_t data[80],before[80];
    for(unsigned i=0;i<80;++i) data[i]=uint8_t(seed*37+i*61);
    put32(data,valid?0x02014b50u:0x04034b50u);
    if(seed==1) { put16(data+28,65535); put16(data+30,65535); put16(data+32,65535); }
    memcpy(before,data,sizeof data);
    GuardState a,b; GuardReader ra,rb; init(a,ra,data,lo,hi,cap); init(b,rb,data,lo,hi,cap);
    GuardRecord oa,ob; GuardOffset xa,xb; memset(&oa,0xa7,sizeof oa); ob=oa; memset(&xa,0xd3,sizeof xa); xb=xa;
    GuardState expected=a; expected.state.pos_lo=lo+46; expected.state.pos_hi=hi+(lo+46<lo);
    if(cap) { expected.state.window_end_lo=lo+64; expected.state.window_end_hi=hi; }
    copy_calls=0;
    int32_t ar=original_archive_central_record_read(0,(nulls&1)?0:&oa.record,&ra.reader,(nulls&2)?0:&xa.value);
    check(test_get_fs_head()==fs_head); unsigned ac=copy_calls; copy_calls=0;
    int32_t br=archive_central_record_read(&rb.reader,(nulls&1)?0:&ob.record,(nulls&2)?0:&xb.value);
    check(ar==(valid?0:-103) && br==ar);
    check(same(&oa,&ob,sizeof oa) && same(&xa,&xb,sizeof xa));
    check(same(&a,&b,sizeof a) && same(&a,&expected,sizeof a));
    check(ra.pre==rb.pre && ra.post==rb.post && ra.reader.state==reinterpret_cast<ArchiveState*>(&a.state) && rb.reader.state==reinterpret_cast<ArchiveState*>(&b.state));
    check(same(ra.reader.reserved04,rb.reader.reserved04,sizeof ra.reader.reserved04) && same(ra.reader.reserved18,rb.reader.reserved18,sizeof ra.reader.reserved18));
    check(ra.reader.base_low==rb.reader.base_low && ra.reader.base_high==rb.reader.base_high && ra.reader.record_low==rb.reader.record_low && ra.reader.record_high==rb.reader.record_high);
    check(same(data,before,sizeof data) && ac==46 && copy_calls==46 && helper_bad==0);
    if(valid && !(nulls&1)) {
        check(oa.record.flags==le16(data+8) && oa.record.method==le16(data+10));
        check(oa.record.compressed_size==le32(data+20) && oa.record.uncompressed_size==le32(data+24));
        check(oa.record.variable_length_sum==le16(data+28)+le16(data+30)+le16(data+32));
    }
    if(valid && !(nulls&2)) check(xa.value==le32(data+42));
    if(!valid || (nulls&1)) { GuardRecord untouched; memset(&untouched,0xa7,sizeof untouched); check(same(&oa,&untouched,sizeof oa)); }
    if(!valid || (nulls&2)) { GuardOffset untouched; memset(&untouched,0xd3,sizeof untouched); check(same(&xa,&untouched,sizeof xa)); }
}
static void script_case(unsigned fail) {
    FullState state; ArchiveReader reader; memset(&state,0xa5,sizeof state); memset(&reader,0x5a,sizeof reader);
    reader.state=reinterpret_cast<ArchiveState*>(&state); reader.base_low=0xfffffff0u; reader.base_high=9; reader.record_low=0x20; reader.record_high=3;
    for(unsigned i=0;i<46;++i) { script_bytes[i]=uint8_t(33+i*19); script_returns[i]=1; }
    put32(script_bytes,0x02014b50u);
    script_returns[fail]=-1; script_index=0; helper_bad=0;
    uint8_t actual[46]; for(unsigned i=0;i<46;++i) actual[i]=script_returns[i]==1?script_bytes[i]:0;
    GuardRecord o; GuardOffset x; memset(&o,0xa7,sizeof o); memset(&x,0xd3,sizeof x);
    int32_t ret=archive_central_record_read(&reader,&o.record,&x.value);
    check(script_index==46 && helper_bad==0 && state.pos_lo==0x10 && state.pos_hi==13);
    if(fail<4) { check(ret==-103); GuardRecord z; GuardOffset q; memset(&z,0xa7,sizeof z); memset(&q,0xd3,sizeof q); check(same(&o,&z,sizeof z) && same(&x,&q,sizeof q)); }
    else { check(ret==0 && o.record.flags==le16(actual+8) && o.record.method==le16(actual+10));
        check(o.record.compressed_size==le32(actual+20) && o.record.uncompressed_size==le32(actual+24));
        check(o.record.variable_length_sum==le16(actual+28)+le16(actual+30)+le16(actual+32) && x.value==le32(actual+42)); }
}
extern "C" int test_main() {
    fs_storage[0]=fs_head; if(test_install_fs(fs_storage)!=0 || test_get_fs_head()!=fs_head) return 1;
    check(original_archive_central_record_read(0,0,0,0)==-102); check(test_get_fs_head()==fs_head);
    check(archive_central_record_read(0,0,0)==-102);
    for(unsigned i=0;i<256;++i) run_case(i,true,i%4,100,2,(i&1)!=0);
    for(unsigned i=0;i<8;++i) run_case(i,false,i%4,0x1000,0,false);
    run_case(1,true,0,3,1,false);
    scripted=true; for(unsigned i=0;i<46;++i) script_case(i);
    if(failures) { test_write("central record failed\n",22); return 1; }
    test_write("central record passed\n",22); return 0;
}
