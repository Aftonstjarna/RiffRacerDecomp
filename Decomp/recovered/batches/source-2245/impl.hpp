#ifndef UI_RECORD20_GROWTH_44BD30_HPP
#define UI_RECORD20_GROWTH_44BD30_HPP

#include <stdint.h>

#ifdef _MSC_VER
#define RIFF_THISCALL __thiscall
#define RIFF_NORETURN __declspec(noreturn)
#elif defined(__i386__)
#define RIFF_THISCALL __attribute__((thiscall))
#define RIFF_NORETURN __attribute__((noreturn))
#else
#define RIFF_THISCALL
#define RIFF_NORETURN
#endif

// Three-word 32-bit vector header observed at Game.exe VA 0x44bd30
// ([ecx], [ecx+4], [ecx+8]) for 20-byte UI/sprite records.
// Addresses are kept as uint32_t so differences wrap modulo 2^32 identically
// on both 32-bit and 64-bit hosts, matching canonical VectorHeader32 layout.
struct UiRecord20Vector {
    uint32_t begin;         // +0x0: _Myfirst
    uint32_t end;           // +0x4: _Mylast
    uint32_t capacity_end;  // +0x8: _Myend

    // External integration dependency, original VA 0x44bc30
    // (accepted reference "sprite-record-reserve-44bc30").
    // Allocates storage for `capacity` 20-byte records, copies existing records
    // via 0x44be90, releases old records via 0x44bdd0 and frees the old block,
    // then commits the new begin/end/capacity_end pointers.
    void RIFF_THISCALL reserve_records(uint32_t capacity);

    // Recovered original Game.exe VA 0x44bd30..0x44bdc2 (RVA 0x4bd30, 146 bytes).
    // Count==1 specialization of std::vector<Record20>::_Reserve with inlined
    // _Grow_to. The original never reads the single stack argument (both call
    // sites at 0x44b9d2 and 0x44ba25 pass the old `end` pointer) and RET 4
    // only discards it.
    void RIFF_THISCALL ensure_spare(uint32_t unused_argument);
};

// Port-supplied replacement for MSVCP120 std::_Xlength_error(char const*)
// called through IAT 0x92d168 with the .rdata string at VA 0x999938
// ("vector<T> too long"). The original does not return. For every possible
// 32-bit header this guard is unreachable (see impl.cpp), but it is retained
// for semantic fidelity.
extern "C" RIFF_NORETURN void ui_record20_length_error(const char* message);
extern const char ui_record20_length_message[];

#endif
