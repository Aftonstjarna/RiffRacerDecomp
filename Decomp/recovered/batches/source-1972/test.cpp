#include "impl.hpp"
#include <stddef.h>
#include <stdint.h>
extern "C" riff::Worker* __attribute__((thiscall)) original_worker_thread_create(riff::Worker*, uint32_t);
extern "C" int test_install_fs(void*);
extern "C" unsigned test_get_fs_head();
extern "C" void test_write(const char*, unsigned);
unsigned char shared_iat[4096] __attribute__((section(".shared_iat"),used,aligned(4)));
extern "C" void* memcpy(void* d, const void* s, size_t n) {
    unsigned char* a = static_cast<unsigned char*>(d);
    const unsigned char* b = static_cast<const unsigned char*>(s);
    for (size_t i=0;i<n;++i) a[i]=b[i];
    return d;
}
extern "C" void* memset(void* d, int c, size_t n) {
    unsigned char* a = static_cast<unsigned char*>(d);
    for (size_t i=0;i<n;++i) a[i]=static_cast<unsigned char>(c);
    return d;
}
namespace {
enum { SIZE=76, OFFSET=16 };
struct Case {
    uint32_t seed, owner, event1, event2, handle, mode, id;
    bool mutate_mode, write_id, mutate_wait_handle;
    int32_t priority_result;
    uint32_t wait_result;
};
struct Run {
    unsigned char actual[SIZE];
    unsigned char expected[SIZE];
    Case c;
    unsigned stage, errors, events, begins, priorities, waits;
    uint32_t seen_handle;
    int32_t seen_priority;
};
Run original_run, recovered_run;
Run* active;
uint32_t fs_storage[8];
void word(unsigned char* b, unsigned off, uint32_t v) {
    for (unsigned i=0;i<4;++i) b[OFFSET+off+i]=static_cast<unsigned char>(v>>(8*i));
}
bool equal(const unsigned char* a,const unsigned char* b) {
    for (unsigned i=0;i<SIZE;++i) if(a[i]!=b[i]) return false;
    return true;
}
riff::Worker* object(Run& r) { return reinterpret_cast<riff::Worker*>(r.actual+OFFSET); }
void check_state(Run& r) { if (!equal(r.actual,r.expected)) ++r.errors; }
void prepare(Run& r, const Case& c) {
    r.c=c; r.stage=r.errors=r.events=r.begins=r.priorities=r.waits=0;
    r.seen_handle=0; r.seen_priority=0;
    for (unsigned i=0;i<SIZE;++i) {
        unsigned char value = c.seed==0 ? 0 : c.seed==1 ? 255 : static_cast<unsigned char>((i*37u+c.seed*19u)^(i>>2));
        r.actual[i]=r.expected[i]=value;
    }
    word(r.expected,0,c.owner); // replaced immediately below with vtable
    word(r.expected,0,0x9fe654); word(r.expected,4,c.owner);
    word(r.expected,8,0x9fe644); word(r.expected,12,1);
    word(r.expected,16,0); word(r.expected,20,0);
    r.expected[OFFSET+40]=0;
}
uint32_t RR_STDCALL event_cb(void* sec,int32_t manual,int32_t initial,const char* name) {
    Run& r=*active;
    if(r.stage!=r.events || r.events>1 || sec || manual!=1 || initial || name) ++r.errors;
    check_state(r);
    uint32_t ret=r.events ? r.c.event2 : r.c.event1;
    if (r.events==0) word(r.expected,28,ret); else word(r.expected,24,ret);
    ++r.events; ++r.stage;
    return ret;
}
uint32_t RR_CDECL begin_cb(void* security,uint32_t stack,riff::WorkerEntry entry,void* arg,uint32_t flags,uint32_t* id) {
    Run& r=*active; ++r.begins;
    if(r.stage!=2 || security || stack || reinterpret_cast<uintptr_t>(entry)!=0x48dc50u ||
       arg!=r.actual+OFFSET+8 || flags || id!=reinterpret_cast<uint32_t*>(r.actual+OFFSET+20)) ++r.errors;
    check_state(r);
    if(r.c.write_id) { *id=r.c.id; word(r.expected,20,r.c.id); }
    if(r.c.mutate_mode) { object(r)->priority_mode=r.c.mode; word(r.expected,12,r.c.mode); }
    word(r.expected,16,r.c.handle);
    ++r.stage;
    return r.c.handle;
}
int32_t RR_STDCALL priority_cb(uint32_t handle,int32_t priority) {
    Run& r=*active; ++r.priorities;
    if(r.stage!=3 || handle!=r.c.handle) ++r.errors;
    uint32_t mode=r.c.mutate_mode?r.c.mode:1;
    int32_t expected=mode==0 ? -1 : mode==2 ? 1 : 0;
    if(priority!=expected) ++r.errors;
    check_state(r); r.seen_handle=handle; r.seen_priority=priority; ++r.stage;
    // Check that the wait reads the current event word, not a cached result.
    if(r.c.mutate_wait_handle) { object(r)->completion_event=0xcafef00du; word(r.expected,28,0xcafef00du); }
    return r.c.priority_result;
}
uint32_t RR_STDCALL wait_cb(uint32_t handle,uint32_t timeout) {
    Run& r=*active; ++r.waits;
    bool skipped=r.c.handle==0xffffffffu;
    uint32_t expected=(!skipped && r.c.mutate_wait_handle) ? 0xcafef00du : r.c.event1;
    if(r.stage!=(skipped?3u:4u) || handle!=expected || timeout!=0xffffffffu) ++r.errors;
    check_state(r); ++r.stage;
    return r.c.wait_result;
}
template <typename T> void bind(unsigned offset,T fn) {
    *reinterpret_cast<T*>(shared_iat+offset)=fn;
}
bool run_case(const Case& c) {
    prepare(original_run,c); prepare(recovered_run,c);
    active=&original_run;
    riff::Worker* o=object(original_run);
    riff::Worker* ret=original_worker_thread_create(o,c.owner);
    if(ret!=o || test_get_fs_head()!=fs_storage[0]) return false;
    check_state(original_run);
    active=&recovered_run;
    riff::Worker* p=object(recovered_run);
    if(p->initialize(c.owner)!=p) return false;
    check_state(recovered_run);
    Run& a=original_run; Run& b=recovered_run;
    unsigned calls=c.handle==0xffffffffu?0:1;
    return a.errors==0 && b.errors==0 && a.events==2 && b.events==2 &&
        a.begins==1 && b.begins==1 && a.priorities==calls && b.priorities==calls &&
        a.waits==1 && b.waits==1 && a.stage==b.stage &&
        a.seen_handle==b.seen_handle && a.seen_priority==b.seen_priority && equal(a.actual,b.actual);
}
}
extern "C" int test_main() {
    fs_storage[0]=0x12345678u;
    if(test_install_fs(fs_storage)!=0 || test_get_fs_head()!=fs_storage[0]) return 1;
    bind(0x114,&event_cb); bind(0x37c,&begin_cb); bind(0xd8,&priority_cb); bind(0x124,&wait_cb);
    riff::worker_services.create_event=&event_cb; riff::worker_services.begin_thread=&begin_cb;
    riff::worker_services.set_priority=&priority_cb; riff::worker_services.wait=&wait_cb;
    riff::worker_services.entry=reinterpret_cast<riff::WorkerEntry>(0x48dc50u);
    const uint32_t modes[]={0,1,2,3,0xffffffffu,0x80000000u};
    const uint32_t handles[]={0,1,0x80000000u,0xffffffffu};
    const uint32_t events[][2]={{0x1111,0x2222},{0,0},{0xffffffffu,0x80000000u}};
    for(unsigned seed=0;seed<4;++seed) for(unsigned e=0;e<3;++e)
    for(unsigned h=0;h<4;++h) for(unsigned m=0;m<7;++m)
    for(unsigned id=0;id<2;++id) for(unsigned mutation=0;mutation<2;++mutation) {
        Case c={seed,seed==0?0u:0xfedcba98u,events[e][0],events[e][1],handles[h],modes[m%6],
                0x1234abcdu,m!=6,id!=0,mutation!=0,mutation?-1:0,mutation?0xffffffffu:0};
        if(!run_case(c)) { const char msg[]="worker create comparison failed\n"; test_write(msg,sizeof(msg)-1); return 2; }
    }
    return 0;
}
