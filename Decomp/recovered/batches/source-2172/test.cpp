#include "impl.hpp"
extern "C" void __attribute__((thiscall)) original_ui_sprite_set_frame(UiSprite*, uint32_t, uint8_t);
extern "C" unsigned test_get_mxcsr();
extern "C" void test_set_mxcsr(unsigned);
extern "C" void test_write(const char*, unsigned);
// Evidence: Game.exe .rdata at 0xa063ec contains positive float zero.
// This section is deliberately checked before use; the trusted coordinator
// may not provide a placement for this nonstandard data fixture.
extern "C" { uint32_t oracle_zero __attribute__((section(".oracle_zero"),used,aligned(4))) = 0; }
static void fill(void* p, unsigned n, unsigned seed) {
    unsigned char* b=static_cast<unsigned char*>(p);
    for(unsigned i=0;i<n;++i) b[i]=static_cast<unsigned char>(seed+i*37u);
}
static bool equal(const void* a,const void* b,unsigned n) {
    const unsigned char* x=static_cast<const unsigned char*>(a);
    const unsigned char* y=static_cast<const unsigned char*>(b);
    for(unsigned i=0;i<n;++i) if(x[i]!=y[i]) return false;
    return true;
}
static float fromBits(uint32_t bits) {
    union { uint32_t u; float f; } value;
    value.u=bits; return value.f;
}
struct Guarded { uint32_t before; UiSprite sprite; uint32_t after; };
static int check(uint32_t frame,uint32_t prior,uint8_t force,uint32_t columns,
                 uint32_t width,uint32_t height,uint32_t originU,uint32_t originV,
                 unsigned mode,bool mapped) {
    Guarded a,b;
    fill(&a,sizeof(a),91); b=a;
    a.sprite.frame=b.sprite.frame=prior;
    a.sprite.columns=b.sprite.columns=columns;
    a.sprite.frameWidth=b.sprite.frameWidth=fromBits(width);
    a.sprite.frameHeight=b.sprite.frameHeight=fromBits(height);
    a.sprite.originU=b.sprite.originU=fromBits(originU);
    a.sprite.originV=b.sprite.originV=fromBits(originV);
    test_set_mxcsr(mode);
    a.sprite.setFrame(frame,force);
    unsigned resultMxcsr=test_get_mxcsr();
    // Independently check the unchanged and reset paths and the only bytes
    // the method may touch, even when the external zero is unavailable.
    Guarded expected=b;
    const bool changed=frame!=prior || force!=0;
    if(changed) {
        expected.sprite.frame=frame;
        expected.sprite.flags|=0x8000u;
        if(frame==0xffffffffu) {
            expected.sprite.u0=0.0f; expected.sprite.v0=0.0f;
            expected.sprite.u1=1.0f; expected.sprite.v1=1.0f;
        } else {
            expected.sprite.u0=a.sprite.u0; expected.sprite.v0=a.sprite.v0;
            expected.sprite.u1=a.sprite.u1; expected.sprite.v1=a.sprite.v1;
        }
    }
    if(!equal(&a,&expected,sizeof(a))) return 3;
    // With no mapped zero constant, sentinel and no-op still exercise the
    // original without touching that address. Never claim full coverage.
    if(mapped || frame==0xffffffffu || (frame==prior && force==0)) {
        test_set_mxcsr(mode);
        original_ui_sprite_set_frame(&b.sprite,frame,force);
        unsigned originalMxcsr=test_get_mxcsr();
        if(!equal(&a,&b,sizeof(a))) {
            const unsigned char* x=reinterpret_cast<const unsigned char*>(&a);
            const unsigned char* y=reinterpret_cast<const unsigned char*>(&b);
            unsigned first=0; while(first<sizeof(a) && x[first]==y[first]) ++first;
            char msg[128]; unsigned vals[]={frame,prior,force,columns,width,height,originU,originV,mode,first,x[first],y[first]};
            unsigned pos=0; const char hex[]="0123456789abcdef";
            for(unsigned q=0;q<12;++q) { for(int z=7;z>=0;--z) msg[pos++]=hex[(vals[q]>>(z*4))&15]; msg[pos++]=' '; } msg[pos++]='\n'; test_write(msg,pos);
            return 1;
        }
        if(resultMxcsr!=originalMxcsr) return 2;
    }
    return 0;
}
extern "C" int test_main() {
    unsigned saved=test_get_mxcsr();
    bool mapped=reinterpret_cast<uintptr_t>(&oracle_zero)==0xa063ec;
    const uint32_t frames[]={0,1,2,7,16,0x7fffffffu,0x80000000u,0xfffffffeu,0xffffffffu};
    const uint32_t cols[]={1,2,3,7,0x7fffffffu,0x80000000u,0xffffffffu};
    const uint32_t widths[]={0x3e800000u,0xbf000000u,0x3f800001u,0x00000001u,0x7f800000u};
    const uint32_t origins[]={0,0x80000000u,0x3e800000u,0xbf000000u,0x7fc00001u,0x7f800001u,0x00000001u,0x80000001u,0x7f800000u};
    for(unsigned mode=0;mode<8;++mode)
      for(unsigned i=0;i<sizeof(frames)/sizeof(frames[0]);++i)
       for(unsigned j=0;j<sizeof(cols)/sizeof(cols[0]);++j)
        for(unsigned k=0;k<sizeof(widths)/sizeof(widths[0]);++k)
         for(unsigned l=0;l<sizeof(origins)/sizeof(origins[0]);++l)
          for(unsigned variant=0;variant<3;++variant) {
            uint32_t prior=variant==1?frames[i]^0x12345678u:frames[i];
            uint8_t force=variant==2?0x80:0;
            int r=check(frames[i],prior,force,cols[j],widths[k],widths[(k+1)%5],origins[l],origins[(l+3)%9],0x1f80u|((mode&3)<<13)|((mode&4)?0x8040u:0),mapped);
            if(r) {test_set_mxcsr(saved);return 10+r;}
          }
    // Invalid grid counts are safe on the no-op and reset branches.
    int zeroNoop=check(5,5,0,0,0x3f800000,0x3f800000,0,0,0x1f80,mapped);
    int zeroReset=check(0xffffffffu,5,0,0,0x3f800000,0x3f800000,0,0,0x1f80,mapped);
    if(zeroNoop || zeroReset) { test_set_mxcsr(saved); return 30; }
    // A simple grid has an independently known rectangle, with and without
    // the nonnegative origin gate. Reapply force to an unchanged frame.
    UiSprite sample; fill(&sample,sizeof(sample),17);
    sample.frame=5; sample.columns=3; sample.frameWidth=0.25f;
    sample.frameHeight=0.5f; sample.originU=0.125f; sample.originV=0.25f;
    sample.flags=0x21u; sample.setFrame(5,1);
    if(sample.u0!=0.625f || sample.v0!=0.75f || sample.u1!=0.875f ||
       sample.v1!=1.25f || sample.flags!=0x8021u) {test_set_mxcsr(saved); return 31;}
    sample.originU=-1.0f; sample.setFrame(5,1);
    if(sample.u0!=0.5f || sample.v0!=0.5f || sample.u1!=0.75f || sample.v1!=1.0f) {
        test_set_mxcsr(saved); return 32;
    }
    // Nonzero force must cause even an unchanged frame to recalculate.
    int r=check(5,5,1,3,0x3e800000,0x3f000000,0,0,0x1f80,mapped);
    test_set_mxcsr(saved);
    if(r) return 20+r;
    if(mapped) { const char s[]="ui-sprite-set-frame: full mapped oracle comparisons passed\n"; test_write(s,sizeof(s)-1); }
    else { const char s[]="ui-sprite-set-frame: sentinel and no-op oracle comparisons passed; calculated frames require fixed zero fixture\n"; test_write(s,sizeof(s)-1); }
    return 0;
}
extern "C" void* memcpy(void* destination,const void* source,unsigned n) {
    unsigned char* d=static_cast<unsigned char*>(destination);
    const unsigned char* s=static_cast<const unsigned char*>(source);
    for(unsigned i=0;i<n;++i) d[i]=s[i];
    return destination;
}
