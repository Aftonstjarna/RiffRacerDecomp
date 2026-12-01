#include "impl.hpp"
#include <stddef.h>
extern "C" bool __attribute__((stdcall)) original_archive_member_verify(ArchiveMember*);
extern "C" int32_t __attribute__((regparm(3))) original_archive_central_record_read(uint32_t, CentralRecord*, ArchiveReader*, uint32_t*);
extern "C" int32_t __attribute__((regparm(3))) original_archive_read_le32(uint32_t, uint32_t*, ArchiveReader*);
extern "C" int test_install_fs(void*);
extern "C" unsigned test_get_fs_head();
extern "C" void test_write(const char*, unsigned);
extern "C" void* memcpy(void* dst, const void* src, unsigned n) {
    uint8_t* d=(uint8_t*)dst; const uint8_t* s=(const uint8_t*)src;
    for (unsigned i=0;i<n;++i) d[i]=s[i];
    return dst;
}
extern "C" void* memset(void* dst, int val, unsigned n) {
    uint8_t* d=(uint8_t*)dst; for (unsigned i=0;i<n;++i) d[i]=uint8_t(val); return dst;
}
typedef void* (*Copy)(void*,const void*,unsigned);
static unsigned copies;
static void* copy_cb(void* d,const void* s,unsigned n) { ++copies; return memcpy(d,s,n); }
Copy copy_iat __attribute__((section(".test_iat"),used,aligned(4))) = copy_cb;
static unsigned fs_data[8];
static const unsigned fs_head=0x12345678;
static unsigned fails;
static void check(bool b) { if(!b) ++fails; }
static bool same(const void* p,const void* q,unsigned n) {
    const uint8_t* a=(const uint8_t*)p; const uint8_t* b=(const uint8_t*)q;
    for(unsigned i=0;i<n;++i) if(a[i]!=b[i]) return false;
    return true;
}
int32_t archive_read_central_record(ArchiveReader* r,CentralRecord* c,uint32_t* o) {
    int32_t v=original_archive_central_record_read(0,c,r,o);
    check(test_get_fs_head()==fs_head); return v;
}
void archive_read_le32(ArchiveReader* r,uint32_t* out) {
    original_archive_read_le32(0,out,r); check(test_get_fs_head()==fs_head);
}
struct FullState {
    uint32_t handle, opaque04, file_end_lo,file_end_hi,last_lo,last_hi;
    uint8_t* data; uint32_t opaque1c;
    uint32_t window_lo,window_hi,window_end_lo,window_end_hi,pos_lo,pos_hi;
    uint8_t* pending_data; uint32_t pending_handle,overlapped[4],event,opaque54;
    uint32_t pending_lo,pending_hi; int32_t pending_size; uint32_t pending; int32_t capacity;
};
static_assert(offsetof(ArchiveReader,record)==0x40,"record layout");
static_assert(offsetof(ArchiveReader,local_header_offset)==0x54,"offset layout");
static_assert(offsetof(ArchiveMember,expected_sum)==0x10,"member layout");
static_assert(offsetof(FullState,pos_lo)==0x30,"state layout");
static_assert(offsetof(FullState,capacity)==0x68,"capacity layout");
struct Fixture { uint32_t before; FullState state; ArchiveReader reader; ArchiveMember member; uint32_t after; };
static void put16(uint8_t* p,uint32_t x) { p[0]=uint8_t(x); p[1]=uint8_t(x>>8); }
static void put32(uint8_t* p,uint32_t x) { for(unsigned i=0;i<4;++i) p[i]=uint8_t(x>>(8*i)); }
static void setup(Fixture& f,uint8_t* data,uint32_t base,uint32_t high,uint32_t start,uint32_t count,uint32_t expected) {
    memset(&f,0xa5,sizeof f);
    f.state.data=data; f.state.file_end_lo=base+512; f.state.file_end_hi=high+(base+512<base);
    f.state.window_lo=base; f.state.window_hi=high;
    f.state.window_end_lo=f.state.file_end_lo; f.state.window_end_hi=f.state.file_end_hi;
    f.state.pending=0; f.state.capacity=512;
    f.reader.state=(ArchiveState*)&f.state; f.reader.entry_count=count;
    f.reader.base_low=base; f.reader.base_high=high; f.reader.central_offset=start;
    f.member.reader=&f.reader; f.member.expected_sum=expected;
}
static void record(uint8_t* data,unsigned at,uint32_t crc,unsigned name,unsigned extra,unsigned comment,bool valid) {
    put32(data+at,valid?0x02014b50u:0x04034b50u);
    put32(data+at+16,crc); put16(data+at+28,name); put16(data+at+30,extra); put16(data+at+32,comment);
}
static void compare(unsigned mode,uint32_t base,uint32_t high,unsigned count,uint32_t expected) {
    uint8_t data[512],saved[512]; for(unsigned i=0;i<512;++i) data[i]=uint8_t(i*23+7);
    record(data,8,0xfffffff0u,3,2,1,mode!=3);
    record(data,60,0x22,0,1,2,mode!=1);
    record(data,109,0x81,0,0,0,mode!=2);
    memcpy(saved,data,sizeof data);
    Fixture a,b; setup(a,data,base,high,8,count,expected); setup(b,data,base,high,8,count,expected);
    copies=0; bool x=original_archive_member_verify(&a.member); check(test_get_fs_head()==fs_head); unsigned ac=copies;
    copies=0; bool y=archive_member_verify(&b.member); unsigned bc=copies;
    check(x==y); check(same(data,saved,sizeof data)); check(ac==bc);
    check(a.before==b.before && a.after==b.after);
    check(same(&a.state,&b.state,sizeof a.state));
    check(a.reader.state==(ArchiveState*)&a.state && b.reader.state==(ArchiveState*)&b.state);
    check(same((uint8_t*)&a.reader+4,(uint8_t*)&b.reader+4,sizeof(ArchiveReader)-4));
    check(a.member.reader==&a.reader && b.member.reader==&b.reader);
    check(same((uint8_t*)&a.member+4,(uint8_t*)&b.member+4,sizeof(ArchiveMember)-4));
    if(mode==0 && count==1) check(x==(expected==0xfffffff0u) && a.reader.current_index==0 && a.reader.current_valid==1);
    if(mode==0 && count==3) check(x==(expected==0x93u) && a.reader.current_index==2 && a.reader.current_valid==1);
    if(mode==1 && count>=2) check(!x && a.reader.current_index==1 && a.reader.current_valid==0);
    if(mode==3) check(!x && a.reader.current_index==0 && a.reader.current_valid==0 && ac==46);
}
extern "C" int test_main() {
    fs_data[0]=fs_head; if(test_install_fs(fs_data)!=0 || test_get_fs_head()!=fs_head) return 1;
    ArchiveMember a,b; memset(&a,0x5a,sizeof a); a.reader=0; b=a;
    check(!original_archive_member_verify(&a)); check(test_get_fs_head()==fs_head);
    check(!archive_member_verify(&b)); check(same(&a,&b,sizeof a));
    compare(0,100,2,1,0xfffffff0u); compare(0,100,2,1,0);
    compare(0,100,2,3,0x93u); compare(0,100,2,3,0x92u);
    compare(1,100,2,3,0xfffffff0u); compare(2,100,2,3,0x12u);
    compare(3,100,2,1,0);
    compare(0,0xfffffff0u,2,3,0x93u);
    compare(0,100,2,0,0x93u); // zero count does not mean an empty list
    if(fails) { test_write("archive verify failed\n",22); return 1; }
    test_write("archive verify passed\n",22); return 0;
}
