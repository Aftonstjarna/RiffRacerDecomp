#include "impl.hpp"
#include <stddef.h>

extern "C" void __attribute__((thiscall)) original_model_viewer_transform_update(ModelViewer*);
extern "C" int test_install_fs(void*);
extern "C" unsigned test_get_fs_head();
extern "C" void test_write(const char*, unsigned);
extern "C" void* memcpy(void* d, const void* s, unsigned n) { unsigned char* a=(unsigned char*)d; const unsigned char* b=(const unsigned char*)s; for(unsigned i=0;i<n;++i)a[i]=b[i]; return d; }
extern "C" void* memset(void* d, int c, unsigned n) { unsigned char* a=(unsigned char*)d; for(unsigned i=0;i<n;++i)a[i]=(unsigned char)c; return d; }

DebugOutput* model_viewer_debug_output;
unsigned char shared_globals[0x1f000] __attribute__((section(".shared_globals"),used,aligned(4)));
static void set_oracle_output(DebugOutput* p) { *reinterpret_cast<DebugOutput**>(shared_globals+0x1d408)=p; }
static unsigned fs_storage[8];
static const unsigned fs_head=0x13572468;
struct LogEntry { unsigned output, a,b,c, fmt; double xyz[3]; };
struct Result { unsigned update_count; unsigned elapsed_bits; int args[3]; unsigned transform_correct; unsigned before_camera_correct; LogEntry log[2]; unsigned prints; };
static Result result;
static ModelViewer* current_viewer;
static CameraOutput* active_camera;
static CameraOutput* replacement_camera;
static DebugOutput output1, output2;
static unsigned mode;
static unsigned which_original;
static unsigned char initial_camera[sizeof(CameraOutput)];
static uint32_t bits(float f) { union {float f; uint32_t u;} x; x.f=f; return x.u; }
static float frombits(uint32_t b) { union {float f; uint32_t u;} x; x.u=b; return x.f; }
static int equal_bytes(const void* x,const void* y,unsigned n) { const unsigned char* a=(const unsigned char*)x; const unsigned char* b=(const unsigned char*)y; for(unsigned i=0;i<n;++i) if(a[i]!=b[i])return 0; return 1; }
static int equal_string(const char* a,const char* b) { while(*a && *a==*b) {++a;++b;} return *a==*b; }
static void write_float(unsigned char* dst, float f) { uint32_t b=bits(f); for(unsigned i=0;i<4;++i) dst[i]=(unsigned char)(b>>(8*i)); }
static uint32_t sample_value(unsigned i);
static void RIFF_THISCALL update_callback(ViewerTransform* t, float elapsed, int a,int b,int c) {
    ++result.update_count; result.elapsed_bits=bits(elapsed); result.args[0]=a; result.args[1]=b; result.args[2]=c;
    result.transform_correct=(t==&current_viewer->transform);
    result.before_camera_correct=equal_bytes(active_camera,initial_camera,sizeof(*active_camera));
    for(unsigned i=0;i<48;++i)t->matrix[i]=(unsigned char)(i*11+mode*7);
    for(unsigned i=0;i<6;++i)write_float(t->matrix+0x18+4*i,frombits(sample_value(i)));
    if(mode & 2) current_viewer->hide_diagnostics=(unsigned char)((mode&1)?0:0x80);
    if(mode & 4) current_viewer->root->camera=replacement_camera;
}
static void RIFF_CDECL print_callback(DebugOutput* out,int a,int b,int c,const char* fmt,...) {
    __builtin_va_list ap; __builtin_va_start(ap,fmt);
    unsigned index=result.prints++;
    if(index<2) {
        LogEntry& l=result.log[index]; l.output=out==&output1?1:out==&output2?2:3; l.a=a;l.b=b;l.c=c;
        l.fmt=(which_original && (uintptr_t)fmt==0x9f9b34)?1:(which_original && (uintptr_t)fmt==0x9f9b4c)?2:equal_string(fmt,"Cam Pos: %.2f %.2f %.2f")?1:equal_string(fmt,"Cam Dir: %.2f %.2f %.2f")?2:3;
        for(unsigned i=0;i<3;++i)l.xyz[i]=__builtin_va_arg(ap,double);
    }
    __builtin_va_end(ap);
    if(index==0 && (mode&8)) {
        write_float(active_camera->matrix+0x18, -7.5f);
        if(which_original) set_oracle_output(&output2); else model_viewer_debug_output=&output2;
    }
}
static ViewerTransformVtable transform_vtable;
static DebugOutputVtable debug_vtable;
static ViewerRoot root;
static ModelViewer viewer;
static CameraOutput camera1, camera2;
static unsigned char expected_transform[48];
static uint32_t sample_value(unsigned i) {
    static const uint32_t finite[6]={0x3f800000,0xc0200000,0x3e800000,0x80000000,0x41200000,0xc1480000};
    static const uint32_t edge[6]={0x7f800000,0xff800000,0x7fc12345,0x00000001,0x80000000,0x7f7fffff};
    return (mode&16)?edge[i]:finite[i];
}
static int run_case(unsigned m, unsigned original, Result* log, unsigned char* snapshot) {
    mode=m; which_original=original;
    memset(&result,0,sizeof(result)); memset(&viewer,0x5a,sizeof(viewer)); memset(&root,0x73,sizeof(root));
    memset(&camera1,0xa5,sizeof(camera1)); memset(&camera2,0x6d,sizeof(camera2));
    root.camera=&camera1; viewer.root=&root; viewer.elapsed=frombits(m==15?0x80000000:0x3f123456);
    viewer.transform.vtable=&transform_vtable; viewer.hide_diagnostics=(m&1)?1:0;
    current_viewer=&viewer; active_camera=&camera1; replacement_camera=&camera2;
    memcpy(initial_camera,&camera1,sizeof(camera1));
    set_oracle_output(&output1); model_viewer_debug_output=&output1;
    if(original) { original_model_viewer_transform_update(&viewer); if(test_get_fs_head()!=fs_head)return 0; }
    else viewer.update_transform();
    *log=result;
    memcpy(snapshot,&viewer,sizeof(viewer)); memcpy(snapshot+sizeof(viewer),&camera1,sizeof(camera1)); memcpy(snapshot+sizeof(viewer)+sizeof(camera1),&camera2,sizeof(camera2));
    return 1;
}
extern "C" int test_main() {
    if(sizeof(void*)!=4 || offsetof(ModelViewer,elapsed)!=0x6c || offsetof(ModelViewer,transform)!=0xb8 || offsetof(ModelViewer,hide_diagnostics)!=0x138 || offsetof(ViewerRoot,camera)!=0x1ac) return 1;
    fs_storage[0]=fs_head; if(test_install_fs(fs_storage)!=0 || test_get_fs_head()!=fs_head)return 2;
    memset(&transform_vtable,0,sizeof(transform_vtable)); transform_vtable.update=&update_callback;
    memset(&debug_vtable,0,sizeof(debug_vtable)); debug_vtable.print=&print_callback; output1.vtable=&debug_vtable; output2.vtable=&debug_vtable;
    unsigned char ref[sizeof(viewer)+2*sizeof(camera1)], got[sizeof(ref)]; Result a,b;
    for(unsigned m=0;m<32;++m) {
        if(!run_case(m,1,&a,ref) || !run_case(m,0,&b,got))return 3;
        if(!equal_bytes(&a,&b,sizeof(a)) || !equal_bytes(ref,got,sizeof(ref)))return 4;
        if(a.update_count!=1 || a.elapsed_bits!=(m==15?0x80000000u:0x3f123456u) || a.args[0]!=1 || a.args[1] || a.args[2] || !a.transform_correct || !a.before_camera_correct) return 5;
        unsigned hidden=(m&2)?((m&1)?0:0x80):((m&1)?1:0);
        if(a.prints!=(hidden?0u:2u))return 6;
        if(!hidden && !(m&16)) {
            if(a.log[0].output!=1 || a.log[0].a!=2 || a.log[0].b!=9 || a.log[0].c!=10 || a.log[0].fmt!=1 || a.log[0].xyz[0]!=0.0 || a.log[0].xyz[1]!=10.0 || a.log[0].xyz[2]!=-12.5) return 7;
            if(a.log[1].output!=((m&8)?2u:1u) || a.log[1].a!=2 || a.log[1].b!=10 || a.log[1].c!=10 || a.log[1].fmt!=2 || a.log[1].xyz[0]!=((m&8)?-7.5:1.0) || a.log[1].xyz[1]!=-2.5 || a.log[1].xyz[2]!=0.25)return 8;
        }
        for(unsigned i=0;i<48;++i) expected_transform[i]=(unsigned char)(i*11+m*7);
        for(unsigned i=0;i<6;++i)write_float(expected_transform+0x18+4*i,frombits(sample_value(i)));
        if(!hidden && (m&8))write_float(expected_transform+0x18,-7.5f);
        if(!equal_bytes(ref+sizeof(viewer)+0x44,expected_transform,48))return 9;
        for(unsigned i=0;i<0x44;++i) if(ref[sizeof(viewer)+i]!=0xa5)return 10;
        for(unsigned i=0;i<sizeof(camera2);++i)if(ref[sizeof(viewer)+sizeof(camera1)+i]!=0x6d)return 11;
    }
    return 0;
}
