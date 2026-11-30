#include "impl.hpp"

// GCC regparm(3) places the dummy, source, and destination in EAX, EDX,
// and ECX; the remaining argument is caller-cleaned on the stack.
extern "C" void* __attribute__((regparm(3))) original_wide_move_elements(unsigned, const void*, void*, uint32_t);
extern "C" int test_install_fs(void*);
extern "C" unsigned test_get_fs_head();
extern "C" void test_write(const char*, unsigned);

__attribute__((section(".shared_iat"),used,aligned(4)))
unsigned char shared_iat[4096];
static unsigned fs_storage[8];
static unsigned calls, bytes_seen;
static void *destination_seen;
static const void *source_seen;
static bool suppress_copy;
static unsigned char a[128], b[128], initial[128];

// This stand-in deliberately records the argument and returns destination;
// it models the CRT's ordinary successful memmove for bounded test ranges.
extern "C" void* memmove(void* dst, const void* src, unsigned n) {
    ++calls; bytes_seen=n; destination_seen=dst; source_seen=src;
    if (!suppress_copy) {
        unsigned char* d=static_cast<unsigned char*>(dst);
        const unsigned char* s=static_cast<const unsigned char*>(src);
        // Use integer addresses to decide copy direction without comparing
        // unrelated pointers; original test is limited to one buffer.
        if (reinterpret_cast<uintptr_t>(d) > reinterpret_cast<uintptr_t>(s)) {
            for (unsigned i=n; i!=0; --i) d[i-1]=s[i-1];
        } else {
            for (unsigned i=0; i<n; ++i) d[i]=s[i];
        }
    }
    return dst;
}
static void reset_observation() {
    calls=bytes_seen=0; destination_seen=0; source_seen=0;
}
static bool normal_case(unsigned dst, unsigned src, unsigned count, unsigned seed) {
    for (unsigned i=0;i<128;++i) a[i]=b[i]=initial[i]=static_cast<unsigned char>(i*73u+seed*19u);
    reset_observation();
    void* ra=wide_move_elements(a+dst,a+src,count);
    unsigned ca=calls, na=bytes_seen;
    if ((count && (destination_seen!=a+dst || source_seen!=a+src)) || (!count && calls)) return false;
    reset_observation();
    void* rb=original_wide_move_elements(0,b+src,b+dst,count);
    if (test_get_fs_head()!=fs_storage[0]) return false;
    if (ra!=a+dst || rb!=b+dst || ca!=calls || na!=bytes_seen) return false;
    if (count && (calls!=1 || bytes_seen!=count*2 || destination_seen!=b+dst || source_seen!=b+src)) return false;
    for (unsigned i=0;i<128;++i) {
        if (a[i]!=b[i]) return false;
        if (i<dst || i>=dst+count*2) { if (a[i]!=initial[i]) return false; }
        else if (a[i]!=initial[src+i-dst]) return false;
    }
    return true;
}
extern "C" int test_main() {
    fs_storage[0]=0x13579bdfu;
    if (test_install_fs(fs_storage)!=0 || test_get_fs_head()!=fs_storage[0]) return 1;
    *reinterpret_cast<void**>(shared_iat+0x4a4)=reinterpret_cast<void*>(&memmove);
    suppress_copy=false;
    for (unsigned seed=0;seed<4;++seed)
        for (unsigned dst=0;dst<=64;++dst)
            for (unsigned src=0;src<=64;++src)
                for (unsigned count=0;count<=16;++count)
                    if (!normal_case(dst,src,count,seed)) return 2;
    // Zero avoids even calling memmove, permitting null operands.
    reset_observation();
    if (wide_move_elements(0,0,0)!=0 || calls) return 3;
    if (original_wide_move_elements(0,0,0,0)!=0 || calls || test_get_fs_head()!=fs_storage[0]) return 4;
    // Intercept oversized calls: the callback checks forwarding without trying
    // to access impossible ranges. Counts are multiplied modulo 2^32.
    suppress_copy=true;
    const uint32_t counts[]={0x80000000u,0x80000001u,0x7fffffffu,0xffffffffu};
    for (unsigned i=0;i<4;++i) {
        reset_observation();
        void* x=wide_move_elements(a,b,counts[i]);
        if (x!=a || calls!=1 || bytes_seen!=counts[i]*uint32_t(2) || destination_seen!=a || source_seen!=b) return 5;
        reset_observation();
        x=original_wide_move_elements(0,b,a,counts[i]);
        if (x!=a || calls!=1 || bytes_seen!=counts[i]*uint32_t(2) || destination_seen!=a || source_seen!=b || test_get_fs_head()!=fs_storage[0]) return 6;
    }
    const char message[]="wide-move-elements: all comparisons passed\n";
    test_write(message,sizeof(message)-1);
    return 0;
}
