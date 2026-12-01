#include "impl.hpp"

extern "C" NarrowString* __attribute__((fastcall)) original_resource_name_normalize_41abf0(NarrowString*, const char*);
extern "C" NarrowString* __attribute__((thiscall)) original_narrow_assign_range(NarrowString*, const char*, uint32_t);
extern "C" void __attribute__((thiscall)) original_resource_manager_construct(void*, const char*);
extern "C" int test_install_fs(void*);
extern "C" unsigned test_get_fs_head();
extern "C" void test_write(const char*, unsigned);

// The memcpy-import reference requires its dedicated, exact 4-byte fixture.
// The separate shared IAT page is not declared because it would overlap it.
extern "C" void* memcpy(void* dst, const void* src, unsigned n) {
    unsigned char* d = static_cast<unsigned char*>(dst);
    const unsigned char* s = static_cast<const unsigned char*>(src);
    for (unsigned i=0; i<n; ++i) d[i] = s[i];
    return dst;
}
extern "C" void* memset(void* dst, int value, unsigned n) {
    unsigned char* d = static_cast<unsigned char*>(dst);
    for (unsigned i=0; i<n; ++i) d[i] = static_cast<unsigned char>(value);
    return dst;
}
static void* copy_callback(void* dst, const void* src, unsigned n) { return memcpy(dst,src,n); }
typedef void* (*Copy)(void*, const void*, unsigned);
Copy copy_iat __attribute__((section(".test_iat"),used,aligned(4))) = copy_callback;
unsigned cookie __attribute__((section(".shared_cookie"),used,aligned(4))) = 0x31415926;
unsigned char globals[0x1f000] __attribute__((section(".shared_globals"),used,aligned(4)));

ResourceNameManager* resource_name_manager;
static unsigned alloc_calls, ctor_calls, assign_calls, bad;
static bool model_mode;
static unsigned char mock_heap[256];
static ResourceNameManager mock_manager;
static unsigned char mock_first[3], mock_last[3];
static bool mock_name_ok;
static unsigned fs_head = 0x12345678;
static unsigned fs_storage[8];
extern "C" NarrowString* resource_narrow_assign_range(NarrowString* out, const char* input, uint32_t n) {
    ++assign_calls;
    if (out->length != 0 || out->capacity != 15 || out->storage.small[0] != 0) ++bad;
    if (model_mode) {
        if (n > 15) {
            out->storage.heap = reinterpret_cast<char*>(mock_heap);
            out->capacity = n | 15u;
        }
        for (uint32_t i=0; i<n; ++i) out->data()[i]=input[i];
        out->data()[n]=0;
        out->length=n;
        return out;
    }
    NarrowString* r = original_narrow_assign_range(out,input,n);
    if (test_get_fs_head() != fs_head) ++bad;
    return r;
}
extern "C" void* resource_allocate(uint32_t count) {
    ++alloc_calls;
    if (!model_mode || count != 0x58 || resource_name_manager != 0) ++bad;
    return &mock_manager;
}
extern "C" void resource_construct_manager(void* p, const char* name) {
    ++ctor_calls;
    mock_first[0]=mock_manager.initial_case_flag;
    mock_first[1]=mock_manager.initial_slash_flag;
    mock_first[2]=mock_manager.initial_slash;
    mock_last[0]=mock_manager.case_flag;
    mock_last[1]=mock_manager.slash_flag;
    mock_last[2]=mock_manager.slash;
    const char expected[]="elAnimationResource";
    mock_name_ok=true;
    for(unsigned i=0;i<sizeof expected;++i) if(name[i]!=expected[i]) mock_name_ok=false;
    if (!model_mode || p!=mock_manager.manager || resource_name_manager!=0) ++bad;
    for (unsigned i=0;i<sizeof mock_manager.manager;++i) mock_manager.manager[i]=0x39;
}

static bool equal(const void* a,const void* b,unsigned n) {
    const unsigned char* x=static_cast<const unsigned char*>(a);
    const unsigned char* y=static_cast<const unsigned char*>(b);
    for(unsigned i=0;i<n;++i) if(x[i]!=y[i]) return false;
    return true;
}
struct GuardedString { uint32_t before; NarrowString str; uint32_t after; };
struct GuardedManager { uint32_t before; ResourceNameManager manager; uint32_t after; };
static unsigned failures;
static void check(bool ok) { if (!ok) ++failures; }
static ResourceNameManager*& global_manager() {
    return *reinterpret_cast<ResourceNameManager**>(globals + 0x1d3dc);
}
static void one(const unsigned char* input, unsigned length, unsigned caseflag, unsigned slashflag, unsigned slash) {
    GuardedString a,b,expected;
    GuardedManager ma,mb,ma_before;
    unsigned char input_before[32];
    memcpy(input_before,input,32);
    memset(&a,0xa5,sizeof a); memset(&b,0xa5,sizeof b); memset(&expected,0xa5,sizeof expected);
    memset(&ma,0x69,sizeof ma);
    ma.manager.case_flag=static_cast<uint8_t>(caseflag);
    ma.manager.slash_flag=static_cast<uint8_t>(slashflag);
    ma.manager.slash=static_cast<uint8_t>(slash);
    memcpy(&mb,&ma,sizeof ma); memcpy(&ma_before,&ma,sizeof ma);
    expected.str.capacity=15; expected.str.length=length;
    for(unsigned i=0;i<length;++i) {
        unsigned char c=input[i];
        if (!caseflag && c>='A' && c<='Z') c=static_cast<unsigned char>(c+32);
        if (slashflag && c=='\\') c=static_cast<unsigned char>(slash);
        expected.str.storage.small[i]=static_cast<char>(c);
    }
    expected.str.storage.small[length]=0;
    global_manager()=&ma.manager;
    ResourceNameManager* before_global=global_manager();
    NarrowString* r=original_resource_name_normalize_41abf0(&a.str,reinterpret_cast<const char*>(input));
    check(test_get_fs_head()==fs_head); check(r==&a.str);
    check(global_manager()==before_global); check(equal(&ma,&ma_before,sizeof ma));
    check(equal(&a,&expected,sizeof a));
    assign_calls=alloc_calls=ctor_calls=bad=0;
    resource_name_manager=&mb.manager;
    r=resource_name_normalize(&b.str,reinterpret_cast<const char*>(input));
    check(r==&b.str); check(test_get_fs_head()==fs_head);
    check(assign_calls==1 && alloc_calls==0 && ctor_calls==0 && bad==0);
    check(resource_name_manager==&mb.manager && equal(&mb,&ma_before,sizeof mb));
    check(equal(&a,&b,sizeof a)); check(equal(input,input_before,32));
    check(cookie==0x31415926);
}
extern "C" int test_main() {
    fs_storage[0]=fs_head;
    if(test_install_fs(fs_storage)!=0 || test_get_fs_head()!=fs_head) return 1;
    // Copy thunk is the only IAT reached: short strings need no allocation.
    static unsigned char text[32];
    const unsigned char alphabet[] = {'A','Z','@','[','a','z','\\','/',0x7f,0x80,0xff,'0','M','_',0xfe};
    const unsigned cases[]={0,1,2,7,14,15};
    const unsigned flags[]={0,1,0x80,0xff};
    const unsigned slashes[]={0,'/', '\\',0x80,0xff};
    for(unsigned n=0;n<sizeof(cases)/sizeof(cases[0]);++n)
      for(unsigned c=0;c<sizeof(flags)/sizeof(flags[0]);++c)
       for(unsigned s=0;s<sizeof(flags)/sizeof(flags[0]);++s)
        for(unsigned t=0;t<sizeof(slashes)/sizeof(slashes[0]);++t) {
          memset(text,0x3b,sizeof text);
          for(unsigned i=0;i<cases[n];++i) text[i]=alphabet[i];
          text[cases[n]]=0;
          one(text,cases[n],flags[c],flags[s],slashes[t]);
        }
    // Empty input does not access or initialize the singleton.
    GuardedString a,b;
    memset(&a,0xa5,sizeof a); memset(&b,0xa5,sizeof b); memset(text,0,sizeof text);
    global_manager()=0; resource_name_manager=0;
    NarrowString* r=original_resource_name_normalize_41abf0(&a.str,reinterpret_cast<const char*>(text));
    check(r==&a.str && global_manager()==0 && test_get_fs_head()==fs_head);
    assign_calls=alloc_calls=ctor_calls=bad=0;
    r=resource_name_normalize(&b.str,reinterpret_cast<const char*>(text));
    check(r==&b.str && resource_name_manager==0 && alloc_calls==0 && ctor_calls==0 && assign_calls==1 && bad==0);
    check(equal(&a,&b,sizeof a));
    // Recovered-only specifications for the paths whose original IAT/data
    // fixtures overlap. The assignment is an explicit controlled double.
    const unsigned lengths[]={1,15,16,17,31,32,63,127};
    for(unsigned k=0;k<sizeof(lengths)/sizeof(lengths[0]);++k) {
        static unsigned char long_input[160];
        for(unsigned i=0;i<sizeof long_input;++i) long_input[i]=0x71;
        for(unsigned i=0;i<lengths[k];++i) long_input[i] = i%3==0?'A':(i%3==1?'\\':'Z');
        long_input[lengths[k]]=0;
        memset(&a,0xa5,sizeof a); memset(&mock_manager,0x69,sizeof mock_manager);
        memset(mock_heap,0xa6,sizeof mock_heap);
        resource_name_manager=0; alloc_calls=ctor_calls=assign_calls=bad=0; model_mode=true;
        r=resource_name_normalize(&a.str,reinterpret_cast<const char*>(long_input));
        check(r==&a.str && a.before==0xa5a5a5a5 && a.after==0xa5a5a5a5);
        check(a.str.length==lengths[k] && a.str.capacity==(lengths[k]>15 ? (lengths[k]|15u):15));
        check(assign_calls==1 && alloc_calls==1 && ctor_calls==1 && bad==0);
        check(resource_name_manager==&mock_manager && mock_name_ok);
        check(mock_first[0]==0 && mock_first[1]==1 && mock_first[2]=='\\');
        check(mock_last[0]==0x69 && mock_last[1]==0x69 && mock_last[2]==0x69);
        check(mock_manager.case_flag==0 && mock_manager.slash_flag==1 && mock_manager.slash=='\\');
        check(mock_manager.padding03==0x69 && mock_manager.padding57==0x69);
        for(unsigned i=0;i<sizeof mock_manager.manager;++i) check(mock_manager.manager[i]==0x39);
        for(unsigned i=0;i<lengths[k];++i) check(a.str.data()[i]==(i%3==0?'a':(i%3==1?'\\':'z')));
        check(a.str.data()[lengths[k]]==0);
        if(lengths[k]>15) check(mock_heap[lengths[k]+1]==0xa6);
        check(test_get_fs_head()==fs_head);
    }
    model_mode=false;
    if(failures) { test_write("normalize comparisons failed\n",29); return 1; }
    test_write("normalize comparisons passed\n",29);
    return 0;
}
