#ifndef RIFF_ARCHIVE_CENTRAL_RECORD_HPP
#define RIFF_ARCHIVE_CENTRAL_RECORD_HPP
#include <stdint.h>

// ArchiveReader's known 32-bit layout at VA 0x5987c0. The remaining fields
// belong to the surrounding archive subsystem and are deliberately opaque.
struct ArchiveState {
    uint8_t reserved00[0x30];
    uint32_t position_low, position_high;
};
struct CentralRecord {
    uint32_t flags, method, compressed_size, uncompressed_size;
    uint32_t variable_length_sum;
};
struct ArchiveReader {
    ArchiveState* state;
    uint8_t reserved04[0x0c];
    uint32_t base_low, base_high;
    uint8_t reserved18[0x08];
    uint32_t record_low, record_high;
    // Integration point: original buffered reader VA 0x597fc0. It returns
    // the number of bytes copied or -1; this routine requests one at a time.
    int32_t read_bytes(uint8_t* destination, int32_t count);
};
// Portable semantic entry. The original is an internal caller-clean register
// convention (ECX reader, EDX record, stack offset), not C++ fastcall or
// thiscall with these three arguments. Integration requires an ABI adapter.
int32_t archive_central_record_read(ArchiveReader* reader, CentralRecord* record,
                                    uint32_t* local_header_offset);
#endif
