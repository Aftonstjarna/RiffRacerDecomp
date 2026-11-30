#ifndef RECORD24_ALLOCATE_HPP
#define RECORD24_ALLOCATE_HPP
#include <stdint.h>

#if defined(_MSC_VER)
#define RECORD24_STDCALL __stdcall
#elif defined(__i386__)
#define RECORD24_STDCALL __attribute__((stdcall))
#else
#define RECORD24_STDCALL
#endif

// Platform integration provides these two cdecl CRT operations. The original
// imports operator new and std::_Xbad_alloc, respectively. The latter normally
// does not return; a returning test callback exposes the original fall-through.
extern "C" void* record24_operator_new(uint32_t bytes);
extern "C" void record24_bad_alloc();
extern "C" void* RECORD24_STDCALL record24_allocate(uint32_t count);
#endif
