#include "impl.hpp"
#include <stddef.h>
#include <stdint.h>
using namespace riff;
extern "C" WorkerView* __attribute__((thiscall)) original_worker_view_construct(WorkerView*,int);
extern "C" int test_install_fs(void*);
extern "C" unsigned test_get_fs_head();
extern "C" {
__attribute__((section(".shared_iat"),used,aligned(4))) unsigned char shared_iat[4096];
__attribute__((section(".shared_cookie"),used,aligned(4))) uint32_t cookie;
__attribute__((section(".shared_globals"),used,aligned(4))) unsigned char globals[0x1f000];
// This fixture is only used when the linker explicitly places it at 0x9fa5a0.
__attribute__((section(".view_vbtable"),used,aligned(4))) uint32_t original_table[2];
}
typedef double Lanes __attribute__((vector_size(16)));
static unsigned sine_calls, cosine_calls, query_calls, sequence; static double sine_arg, cosine_arg; static int query_arg, query_result;
static double sin_result, cos_result;
static double controlled_sine(double x) { ++sine_calls; sequence=sequence*10+1; sine_arg=x; return sin_result; }
static double controlled_cosine(double x) { ++cosine_calls; sequence=sequence*10+2; cosine_arg=x; return cos_result; }
extern "C" __attribute__((noinline,force_align_arg_pointer)) Lanes sine_oracle(Lanes x) { Lanes y={controlled_sine(x[0]),0}; return y; }
extern "C" __attribute__((noinline,force_align_arg_pointer)) Lanes cosine_oracle(Lanes x) { Lanes y={controlled_cosine(x[0]),0}; return y; }
namespace riff { float view_sine(float x) { return static_cast<float>(controlled_sine(x)); } float view_cosine(float x) { return static_cast<float>(controlled_cosine(x)); } int view_display_query(int x) { ++query_calls; sequence=sequence*10+3; query_arg=x; return query_result; } }
struct Manager { void** vtable; uint32_t guard; };
static void* manager_table[4]; static Manager manager;
extern "C" int __attribute__((thiscall)) query_oracle(Manager* m,int x) { if(m!=&manager) query_arg=999; else query_arg=x; ++query_calls; sequence=sequence*10+3; return query_result; }
static void fill(void* p,unsigned n,unsigned char v) { unsigned char* b=(unsigned char*)p; for(unsigned i=0;i<n;++i)b[i]=v; }
static bool same(const void* a,const void* b,unsigned n) { const unsigned char* x=(const unsigned char*)a; const unsigned char* y=(const unsigned char*)b; for(unsigned i=0;i<n;++i)if(x[i]!=y[i])return false; return true; }
struct Box { uint32_t before; WorkerView view; uint32_t after; };
static uint32_t alternate_table[2];
static int run_case(int full, int result, unsigned pattern, unsigned displacement, unsigned head) {
 Box a,b; fill(&a,sizeof a,(unsigned char)pattern); fill(&b,sizeof b,(unsigned char)pattern);
 alternate_table[0]=0; alternate_table[1]=displacement;
 if (!full) a.view.vbtable=b.view.vbtable=(uint32_t)(uintptr_t)alternate_table;
 sin_result=-0.31250001; cos_result=0.81250001; query_result=result;
 sine_calls=cosine_calls=query_calls=sequence=0; sine_arg=cosine_arg=0; query_arg=-1;
 WorkerView* ar=a.view.construct(full); unsigned sc=sine_calls,cc=cosine_calls,qc=query_calls; double sa=sine_arg,ca=cosine_arg; int qa=query_arg; unsigned order=sequence;
 sine_calls=cosine_calls=query_calls=sequence=0; sine_arg=cosine_arg=0; query_arg=-1;
 WorkerView* br=original_worker_view_construct(&b.view,full);
 if(test_get_fs_head()!=head) return 1;
 if(ar!=&a.view || br!=&b.view || !same(&a,&b,sizeof a)) return 2;
 if(sc!=1 || cc!=1 || qc!=1 || sine_calls!=sc || cosine_calls!=cc || query_calls!=qc || sine_arg!=sa || cosine_arg!=ca || query_arg!=qa || qa!=0 || order!=123 || sequence!=order) return 3;
 if(sa!=(double)0.52359879f || ca!=sa) return 4;
 return 0;
}
extern "C" int test_main() {
 if(sizeof(WorkerView)!=0xfc || offsetof(WorkerView,transforms)!=0x44 || offsetof(WorkerView,virtual_vtable)!=0xf4) return 1;
 uint32_t fs[8]={0x31415926}; if(test_install_fs(fs)!=0 || test_get_fs_head()!=fs[0]) return 2;
 cookie=0x9e3779b9; manager.vtable=manager_table; manager.guard=0x12345678; manager_table[3]=(void*)query_oracle;
 *(Manager**)(&globals[0x1d408])=&manager;
 *(void**)(&shared_iat[0x420])=(void*)sine_oracle; *(void**)(&shared_iat[0x42c])=(void*)cosine_oracle;
 // The accepted shared sections do not include 0x9fa5a0. If no fixed
 // mapping is provided, exercise the zero virtual-base-construction path.
 if ((uintptr_t)original_table==0x9fa5a0) { original_table[0]=0; original_table[1]=0xf4; for(unsigned p=0;p<4;++p) for(int q=0;q<2;++q) { int r=run_case(1,q,0x11+p*0x31,0xf4,fs[0]); if(r)return 10+r; } }
 for(unsigned p=0;p<4;++p) for(int q=0;q<3;++q) for(unsigned d=0;d<2;++d) { int r=run_case(0,q==2?-7:q,0x11+p*0x31,d?0xf4:0x40,fs[0]); if(r)return 20+r; }
 return manager.guard==0x12345678 ? 0 : 30;
}
