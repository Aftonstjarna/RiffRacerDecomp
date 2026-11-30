#include "impl.hpp"
extern "C" void WORKER_THISCALL original_worker_flush_slot(Worker*, uint8_t);
extern "C" int test_install_fs(void*);
extern "C" unsigned test_get_fs_head();
extern "C" {
unsigned char shared_iat[4096] __attribute__((section(".shared_iat"),used,aligned(4)));
unsigned char shared_globals[0x1f000] __attribute__((section(".shared_globals"),used,aligned(4)));
}
WorkerEvents* worker_events;
WorkerClock* worker_clock;
WorkerEventFunction worker_reset_event;
WorkerEventFunction worker_set_event;
static unsigned fs_storage[8];
static unsigned stage, bad, calls, release_count;
static Worker* active;
static WorkerEvents* events_active;
static WorkerClock* clock_active;
static int change_mode;
static int WORKER_STDCALL on_reset(void* h) {
    if (stage != 0 || h != events_active->reset_event[active->event_index] || events_active->published[active->event_index] != active->current) ++bad;
    stage = 1; ++calls; return 0;
}
static int WORKER_STDCALL on_set(void* h) {
    if (stage != 1 || h != events_active->set_event[active->event_index] || !active->current) ++bad;
    stage = 2; ++calls; return 0;
}
static void WORKER_THISCALL on_clock(WorkerClock* c) {
    if (stage != 2 || c != clock_active || active->current != 0) ++bad;
    stage = 3; ++calls;
    if (change_mode) c->index = 9;
}
static void WORKER_THISCALL on_release(WorkerOwner* o, int flag) {
    if (o->references != 0 || flag != 1 || stage != 0) ++bad;
    ++release_count;
    if (change_mode) { active->records.begin++; active->records.end = active->records.begin; active->cursor78=0xabcdefff; active->cursor84=0x98712345; }
}
struct ObjectPair { WorkerObject object; uint32_t pad; WorkerOwner owner; };
struct Fixture {
    Worker worker;
    WorkerSlot slot;
    WorkerEvents events;
    WorkerClock clock;
    WorkerClockTable clock_table;
    WorkerOwnerTable owner_table;
    WorkerObjectTable object_table;
    ObjectPair objects[3];
    WorkerRecord records[4];
};
static Fixture fixtures[2];
static void fill(void* p, unsigned n, unsigned char v) { unsigned char* b=(unsigned char*)p; for (unsigned i=0;i<n;++i) b[i]=v; }
static int same(const void* a,const void* b,unsigned n) { const unsigned char* x=(const unsigned char*)a; const unsigned char* y=(const unsigned char*)b; for(unsigned i=0;i<n;++i) if(x[i]!=y[i]) return 0; return 1; }
static void init(Fixture& f, unsigned index, unsigned ci, unsigned ri, unsigned flag, int mode) {
    fill(&f,sizeof(f),0x5a);
    f.worker.current=&f.slot; f.worker.event_index=index; f.worker.clock_index=0x98765432; f.worker.record_index=ri;
    f.worker.flush_count=0xffffffffu; f.worker.flag1=0xa5; f.worker.flag2=0x77;
    f.worker.cursor30=0x12345678; f.worker.cursor34=0x98765432; f.worker.cursor78=0x11112222; f.worker.cursor7c=0x33334444; f.worker.cursor84=0x55556666; f.worker.cursor88=0x77778888;
    f.worker.records.begin=f.records; f.worker.records.end=mode == 1 ? f.records : f.records+4;
    f.events.reset_event[0]=(void*)0x1111; f.events.reset_event[1]=(void*)0x2222;
    f.events.set_event[0]=(void*)0x3333; f.events.set_event[1]=(void*)0x4444;
    f.events.published[0]=(WorkerSlot*)0x5555; f.events.published[1]=(WorkerSlot*)0x6666;
    f.clock.table=&f.clock_table; f.clock.index=ci; f.clock_table.advance=on_clock;
    f.owner_table.release=on_release; f.object_table.owner_offset=8;
    for (unsigned i=0;i<3;++i) { f.objects[i].object.table=&f.object_table; f.objects[i].owner.table=&f.owner_table; f.objects[i].owner.references=i==0?1:(i==1?2:0); }
    f.records[0].object=&f.objects[0].object; f.records[1].object=&f.objects[1].object; f.records[2].object=&f.objects[1].object; f.records[3].object=&f.objects[2].object;
    (void)flag;
}
// Normalize only addresses within the fixture so the complete object can be compared.
static uint32_t relative(const Fixture& f, const void* p) { uintptr_t v=(uintptr_t)p, b=(uintptr_t)&f; return v>=b && v<=b+sizeof(f) ? (uint32_t)(v-b+0x10000) : (uint32_t)v; }
static void normalize(Fixture& f) {
    f.worker.current=(WorkerSlot*)relative(f,f.worker.current);
    f.worker.records.begin=(WorkerRecord*)relative(f,f.worker.records.begin); f.worker.records.end=(WorkerRecord*)relative(f,f.worker.records.end);
    for (unsigned i=0;i<2;++i) f.events.published[i]=(WorkerSlot*)relative(f,f.events.published[i]);
    f.clock.table=(WorkerClockTable*)relative(f,f.clock.table);
    for(unsigned i=0;i<3;++i) { f.objects[i].object.table=(WorkerObjectTable*)relative(f,f.objects[i].object.table); f.objects[i].owner.table=(WorkerOwnerTable*)relative(f,f.objects[i].owner.table); }
    for(unsigned i=0;i<4;++i) f.records[i].object=(WorkerObject*)relative(f,f.records[i].object);
}
static int run_case(unsigned idx,unsigned ci,unsigned ri,unsigned flag,int mode) {
    unsigned result_calls[2], result_releases[2];
    for(unsigned k=0;k<2;++k) {
        Fixture& f=fixtures[k]; init(f,idx,ci,ri,flag,mode); active=&f.worker; events_active=&f.events; clock_active=&f.clock;
        worker_events=&f.events; worker_clock=&f.clock; worker_reset_event=on_reset; worker_set_event=on_set;
        *(WorkerEvents**)(shared_globals+0xcc44)=&f.events;
        *(WorkerClock**)(shared_globals+0xcc74)=&f.clock;
        *(WorkerEventFunction*)(shared_iat+0x104)=on_reset; *(WorkerEventFunction*)(shared_iat+0x120)=on_set;
        stage=bad=calls=release_count=0; change_mode=(mode==2);
        if (k) { original_worker_flush_slot(&f.worker,(uint8_t)flag); if (test_get_fs_head()!=0x1234abcd) return 1; }
        else f.worker.flush_slot((uint8_t)flag);
        if (bad || stage!=3 || calls!=3) return 2;
        if (release_count != (flag && mode!=1 ? 2u : 0u)) return 3;
        if (f.worker.flush_count!=0 || f.worker.current || f.slot.flush!=(uint8_t)flag || f.slot.flag1!=0xa5 || f.slot.flag2!=0x77) return 4;
        unsigned expected_event=idx+1; if(expected_event>=2) expected_event=0;
        unsigned expected_ri=ri+1; if(expected_ri>=3) expected_ri=0;
        unsigned expected_ci=ci+1; if(expected_ci>=3) expected_ci=0; if(mode==2) expected_ci=9;
        if(f.worker.event_index!=expected_event || f.worker.record_index!=expected_ri || f.worker.clock_index!=expected_ci) return 5;
        if(*(uint32_t*)((uint8_t*)&f.worker+0x2ca0+expected_ri*12)!=0) return 6;
        if(f.events.published[idx]!=&f.slot || f.events.published[1-idx]!=(WorkerSlot*)(idx ? 0x5555 : 0x6666)) return 7;
        result_calls[k]=calls; result_releases[k]=release_count; normalize(f);
    }
    if(result_calls[0]!=result_calls[1] || result_releases[0]!=result_releases[1] || !same(&fixtures[0],&fixtures[1],sizeof(Fixture))) return 8;
    return 0;
}
extern "C" int test_main() {
    fs_storage[0]=0x1234abcd; if(test_install_fs(fs_storage)!=0) return 100;
    const unsigned indices[]={0,1}; const unsigned counters[]={0,1,2,3,0xffffffffu}; const unsigned flags[]={0,1,0x80,0xff};
    for(unsigned i=0;i<2;++i) for(unsigned j=0;j<5;++j) for(unsigned k=0;k<5;++k) for(unsigned l=0;l<4;++l) for(int m=0;m<3;++m) {
        int r=run_case(indices[i],counters[j],counters[k],flags[l],m); if(r) return r;
    }
    return 0;
}
