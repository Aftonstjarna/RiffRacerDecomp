#ifndef RIFF_ARCHIVE_READ_LE16_HPP
#define RIFF_ARCHIVE_READ_LE16_HPP
#include <stdint.h>

// The reader object begins with a pointer to the underlying archive state.
// Its remaining layout and the helper's complete contract are outside scope.
struct ArchiveReader {
    void* state;
    // VA 0x597fc0: the original receives this in ECX, destination in EDX,
    // and count on the stack. The platform adapter implements this dependency.
    int32_t read_bytes(uint8_t* destination, int32_t count);
};

// VA 0x598150: ECX=reader, EDX=result, caller-clean return. A portable
// fastcall function models the observed two-register entry point.
#if defined(_MSC_VER)
#define RIFF_FASTCALL __fastcall
#elif defined(__GNUC__) && defined(__i386__)
#define RIFF_FASTCALL __attribute__((fastcall))
#else
#define RIFF_FASTCALL
#endif
extern "C" int32_t RIFF_FASTCALL archive_read_le16(ArchiveReader* reader, uint32_t* result);
#endif
