#ifndef RIFF_HTTP_RESPONSE_STRING_ASSIGN_HPP
#define RIFF_HTTP_RESPONSE_STRING_ASSIGN_HPP

#include <stdint.h>

/* Original methods are i386 thiscall: ECX carries `this`, the remaining
   arguments are on the stack and the callee pops them.  MSVC2013 supplies
   that convention by default for members; GCC needs the attribute. */
#ifdef _MSC_VER
#define RIFF_THISCALL __thiscall
#elif defined(__i386__)
#define RIFF_THISCALL __attribute__((thiscall))
#else
#define RIFF_THISCALL
#endif

/* The original returns a four-byte iterator object through the MSVC hidden
   return pointer ([ebp+8] in the disassembly) and only stores its char*
   member there.  The user-provided constructor keeps the type non-POD, which
   is what makes MSVC2013 return it in memory rather than in EAX, matching the
   observed calling convention. */
struct NarrowStringIterator {
    char* pointer;
    explicit NarrowStringIterator(char* position) : pointer(position) {}
};

/* MSVC2013 std::basic_string<char> object, x86 release layout:
      +0x00  16-byte local buffer / heap pointer union
      +0x10  length
      +0x14  capacity (values >= 16 select the heap pointer)
   The assigned routine is a method of this object; it is the string at
   parser offset +0x84 in the three 0x5c1d70 callers. */
struct NarrowString {
    union Storage {
        char local[16];
        char* heap;
    } storage;
    uint32_t length;
    uint32_t capacity;

    /* Dependency, not recovered here: Game.exe 0x416660, the accepted
       narrow-erase reference (std::string::erase(offset, count)). */
    NarrowString* RIFF_THISCALL erase(uint32_t offset, uint32_t count);

    /* Assigned routine: Game.exe 0x5a07d0..0x5a081a (74 bytes).
       Converts two raw character pointers that may be null into an erase
       offset/count, erases that range, and returns an iterator at the erase
       position.  The registry name says "assign", but the original performs
       no assignment or copy: its only string mutation is the call to
       0x416660 with (first - data, last - first). */
    NarrowStringIterator RIFF_THISCALL erase_range(const char* first,
                                                   const char* last);
};

#endif
