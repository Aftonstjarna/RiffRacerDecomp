#include "impl.hpp"
#include <stddef.h>
extern "C" void RIFF_THISCALL original_worker_prepare_cleanup(CleanupWorker*);
extern "C" uint32_t RIFF_THISCALL original_worker_collect_slot(CleanupWorker*);
extern "C" void RIFF_THISCALL original_worker_flush_slot(CleanupWorker*, uint8_t);
extern "C" int test_install_fs(void*);
extern "C" unsigned test_get_fs_head();
unsigned char shared_iat[4096] __attribute__((section(".shared_iat"),used,aligned(4)));
unsigned char shared_globals[0x1f000] __attribute__((section(".shared_globals"),used,aligned(4)));
CleanupServices cleanup_services;
struct Clock;
struct ClockVtable { void* pad[17]; void (RIFF_THISCALL *advance)(Clock*); };
struct Clock { ClockVtable* vtable; unsigned char pad[0x244]; uint32_t index; };
struct Pair { CleanupObject object; uint32_t pad; CleanupOwner owner; };
struct Fixture {
    unsigned char worker[0x2d20];
    unsigned char events[0xba4];
    Clock clock;
    ClockVtable clock_vtable;
    CleanupList list;
    CleanupMarked marks[3];
    CleanupMarked* mark_pointers[3];
    CleanupRecord records[3];
    Pair pair;
    CleanupObjectVtable object_vtable;
    CleanupOwnerVtable owner_vtable;
};
static Fixture f, snapshot;
static unsigned fs_storage[8], log_values[128], snapshot_log[128], log_count, snapshot_log_count, bad, mutate, release_count, snapshot_release_count;
static CleanupWorker* w;
static unsigned char* bytes;
static uint32_t& word(unsigned char* p, unsigned offset) { return *reinterpret_cast<uint32_t*>(p+offset); }
static void fill(void* p,unsigned n,unsigned char v) { unsigned char* q=(unsigned char*)p; while(n--) *q++=v; }
static void copy(void* d,const void* s,unsigned n) { unsigned char* a=(unsigned char*)d; const unsigned char* b=(const unsigned char*)s; while(n--) *a++=*b++; }
static bool same(const void* d,const void* s,unsigned n) { const unsigned char* a=(const unsigned char*)d; const unsigned char* b=(const unsigned char*)s; while(n--) if(*a++!=*b++) return false; return true; }
static void log(unsigned v) { if(log_count<128) log_values[log_count++]=v; else bad=1; }
static uint32_t RIFF_STDCALL wait_cb(void* h, uint32_t timeout) { if(timeout!=0xffffffffu) bad=1; if ((h==(void*)0x30 || h==(void*)0x20) && (!w->active || w->saved_cc != (mutate==3 ? 0u : 0x12345678u))) bad=1; log(0x10000000u | (uint32_t)(uintptr_t)h); return 0x102; }
static int RIFF_STDCALL set_cb(void* h) { if(h==(void*)0x10 && w->active && w->saved_cc!=0 && w->saved_cc!=0x12345678) bad=1; log(0x20000000u | (uint32_t)(uintptr_t)h); return 0; }
static int RIFF_STDCALL reset_cb(void* h) { log(0x30000000u | (uint32_t)(uintptr_t)h); return 0; }
static void RIFF_THISCALL advance(Clock* c) {
    log(0x40000000u | c->index);
    if(mutate==1 && c->index==2) { w->active=7; w->saved_cc=0xabcdef01; }
    if(mutate==2 && c->index==2) { w->records_end=f.records+3; }
}
static void RIFF_THISCALL release(CleanupOwner* o,int flag) { if(o!=&f.pair.owner || o->references!=0 || flag!=1) bad=1; ++release_count; log(0x50000000); }
static void collect(CleanupWorker* x) { original_worker_collect_slot(x); }
static void flush(CleanupWorker* x,uint8_t flag) { original_worker_flush_slot(x,flag); }
static void setup(unsigned scenario) {
    fill(&f,sizeof(f),0x5a); w=reinterpret_cast<CleanupWorker*>(f.worker); bytes=f.worker;
    f.clock.vtable=&f.clock_vtable; f.clock.index=0; f.clock_vtable.advance=advance;
    f.list.begin=f.mark_pointers; f.list.end=f.mark_pointers+(scenario==0 ? 0 : 3);
    for(unsigned i=0;i<3;++i) { f.mark_pointers[i]=&f.marks[i]; f.marks[i].mark=0x55; }
    f.pair.object.vtable=&f.object_vtable; f.object_vtable.owner_offset=8;
    f.pair.owner.vtable=&f.owner_vtable; f.pair.owner.references=2; f.owner_vtable.release=release;
    f.records[0].object=&f.pair.object; f.records[1].object=0; f.records[2].object=&f.pair.object;
    w->records_begin=f.records; w->records_end=f.records;
    w->cursor30=0x12341234; w->cursor34=0x76547654; w->cursor78=0x55556666; w->cursor7c=0x33334444; w->cursor84=0x77778888; w->cursor88=0x9999aaaa;
    w->event_c0=(void*)0x10; w->event_c4=(void*)0x20; w->event_c8=(void*)0x30;
    w->active=scenario==0 ? 0 : 1; w->saved_cc=scenario==1 ? 0 : 0x12345678;
    word(bytes,0x2cd0)=scenario==3 ? 1 : 0; word(bytes,0x2cd8)=0; word(bytes,0x28)=0;
    bytes[0x2d11]=0x34; bytes[0x2d12]=0x56;
    for(unsigned i=0;i<2;++i) { unsigned base=0x2944+i*0x1ac; for(unsigned j=0;j<8;++j) { word(bytes,base+j*12)=0; word(bytes,base+j*12+4)=0; } }
    *reinterpret_cast<void**>(f.events+0x458)=(void*)0x40;
    *reinterpret_cast<void**>(f.events+0x45c)=(void*)0x41;
    *reinterpret_cast<void**>(f.events+0x460)=(void*)0x50;
    *reinterpret_cast<void**>(f.events+0x464)=(void*)0x51;
    f.events[0xba0]=scenario==3 ? 0 : 1;
    *(void**)(shared_globals+0xcc44)=f.events;
    *(Clock**)(shared_globals+0xcc74)=&f.clock;
    *(CleanupList**)(shared_globals+0xcc70)=&f.list;
    *(CleanupWait*)(shared_iat+0x124)=wait_cb;
    *(CleanupEvent*)(shared_iat+0x120)=set_cb;
    *(CleanupEvent*)(shared_iat+0x104)=reset_cb;
    cleanup_services.wait=wait_cb; cleanup_services.set_event=set_cb; cleanup_services.reset_event=reset_cb;
    cleanup_services.collect=collect; cleanup_services.flush=flush;
    cleanup_services.list=(CleanupList**)(shared_globals+0xcc70);
    mutate=scenario==4 ? 1 : scenario==5 ? 2 : scenario==1 ? 3 : 0; log_count=bad=release_count=0;
}
static int run(unsigned scenario) {
    setup(scenario); original_worker_prepare_cleanup(w);
    if(test_get_fs_head()!=0x1234abcd || bad) return 1;
    unsigned pos=0;
    if(scenario!=0) {
        const unsigned prefix[]={0x10000030,0x20000010,0x10000020,0x30000030};
        for(unsigned i=0;i<4;++i) if(log_values[pos++]!=prefix[i]) return 10;
    }
    unsigned first=(scenario==3 ? 1 : 0);
    for(unsigned i=0;i<2;++i) {
        unsigned index=(first+i)%2;
        if(scenario==3 && log_values[pos++]!=0x10000050u+index) return 11;
        if(log_values[pos++]!=0x30000050u+index || log_values[pos++]!=0x20000040u+index || log_values[pos++]!=0x40000001u+i) return 12;
    }
    if(scenario==5 && log_values[pos++]!=0x50000000) return 13;
    if(scenario>=2 && scenario!=4 && log_values[pos++]!=0x20000010) return 14;
    if(pos!=log_count) return 15;
    if(w->mark_slot0!=1 || w->mark_slot1!=1 || w->cursor34!=w->cursor30 || w->cursor7c!=w->cursor78 || w->cursor88!=w->cursor84) return 2;
    if(scenario==0 && (w->active!=0 || w->saved_cc!=0x12345678)) return 3;
    if(scenario==1 && (w->active!=0 || w->saved_cc!=0)) return 4;
    if(scenario>=2 && scenario!=4 && (w->active!=1 || w->saved_cc!=0x12345678)) return 5;
    if(scenario==4 && (w->active!=7 || w->saved_cc!=0xabcdef01)) return 6;
    if(release_count!=(scenario==5 ? 1u : 0u)) return 7;
    for(unsigned i=0;i<3;++i) if(f.marks[i].mark!=(scenario==0 ? 0x55 : 1)) return 8;
    copy(&snapshot,&f,sizeof(f)); snapshot_release_count=release_count; snapshot_log_count=log_count; copy(snapshot_log,log_values,log_count*sizeof(unsigned));
    setup(scenario); w->prepare_cleanup();
    if(test_get_fs_head()!=0x1234abcd || bad || release_count!=snapshot_release_count || log_count!=snapshot_log_count || !same(log_values,snapshot_log,log_count*sizeof(unsigned)) || !same(&f,&snapshot,sizeof(f))) return 9;
    return 0;
}
extern "C" int test_main() {
    if(sizeof(void*)!=4 || offsetof(CleanupWorker,active)!=0xd1 || offsetof(CleanupWorker,mark_slot0)!=0x29d5 || offsetof(CleanupWorker,mark_slot1)!=0x2b81 || sizeof(CleanupRecord)!=24) return 100;
    fs_storage[0]=0x1234abcd; if(test_install_fs(fs_storage)!=0 || test_get_fs_head()!=fs_storage[0]) return 101;
    for(unsigned i=0;i<6;++i) { int r=run(i); if(r) return 10*i+r; }
    return 0;
}
