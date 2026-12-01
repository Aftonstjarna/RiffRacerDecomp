#ifndef RIFF_ARCHIVE_MEMBER_VERIFY_HPP
#define RIFF_ARCHIVE_MEMBER_VERIFY_HPP
#include <stdint.h>

// The fixed fields accessed by VA 0x560cb0. Pointers and offsets describe the
// 32-bit original layout; the opaque bytes belong to the archive subsystem.
struct ArchiveState {
    uint8_t opaque00[0x30];
    uint32_t position_low, position_high;
};
struct CentralRecord {
    uint32_t flags, method, compressed_size, uncompressed_size;
    uint32_t variable_length_sum;
};
struct ArchiveReader {
    ArchiveState* state;
    uint32_t opaque04, entry_count, opaque0c;
    uint32_t base_low, base_high, current_index, opaque1c;
    uint32_t record_low, record_high, current_valid;
    uint8_t opaque2c[0x10];
    uint32_t central_offset;
    CentralRecord record;
    uint32_t local_header_offset;
};
struct ArchiveMember {
    ArchiveReader* reader;
    uint8_t opaque04[12];
    uint32_t expected_sum;
};
// Integration points, corresponding to 0x5987c0 and 0x5981c0. The parser
// fills record/offset only on success; read_le32 writes a value even on EOF.
int32_t archive_read_central_record(ArchiveReader*, CentralRecord*, uint32_t*);
void archive_read_le32(ArchiveReader*, uint32_t*);
// The original takes this single argument on the stack and callee-cleans it.
#ifdef _MSC_VER
#define RIFF_STDCALL __stdcall
#elif defined(__i386__)
#define RIFF_STDCALL __attribute__((stdcall))
#else
#define RIFF_STDCALL
#endif
bool RIFF_STDCALL archive_member_verify(ArchiveMember* member);
#endif
