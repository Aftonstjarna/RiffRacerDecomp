#ifndef RIFF_ARCHIVE_READ_LE32_HPP
#define RIFF_ARCHIVE_READ_LE32_HPP
#include <stdint.h>

// Only the first field of the archive reader has been identified. The
// buffered reader at 0x597fc0 owns the interpretation of its state.
struct ArchiveReader {
    void* state;
    // Port integration point for the original one-byte buffered read.
    int32_t read_bytes(uint8_t* destination, int32_t count);
};

// VA 0x5981c0 takes reader in ECX and output in EDX, with caller-clean
// return. This is an internal register convention, not ordinary thiscall.
#if defined(_MSC_VER)
#define RIFF_FASTCALL __fastcall
#elif defined(__GNUC__) && defined(__i386__)
#define RIFF_FASTCALL __attribute__((fastcall))
#else
#define RIFF_FASTCALL
#endif
extern "C" int32_t RIFF_FASTCALL archive_read_le32(ArchiveReader* reader, uint32_t* result);
#endif
