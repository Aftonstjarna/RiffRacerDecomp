#include "impl.hpp"

static uint32_t read_byte(ArchiveReader* reader) {
    uint8_t byte;
    return reader->read_bytes(&byte, 1) == 1 ? byte : 0;
}
static uint32_t read_u16(ArchiveReader* reader) {
    uint32_t low = read_byte(reader);
    uint32_t high = read_byte(reader);
    return low + (high << 8);
}
// The original helper at 0x5981c0 substitutes zero per failed byte and
// always returns zero, even on an underlying read error.
static uint32_t read_u32(ArchiveReader* reader) {
    uint32_t b0 = read_byte(reader);
    uint32_t b1 = read_byte(reader);
    uint32_t b2 = read_byte(reader);
    uint32_t b3 = read_byte(reader);
    return b0 + (b1 << 8) + (b2 << 16) + (b3 << 24);
}
int32_t archive_central_record_read(ArchiveReader* reader, CentralRecord* record,
                                    uint32_t* local_header_offset) {
    if (!reader) return -102;
    uint64_t position = (uint64_t(reader->base_high) << 32) | reader->base_low;
    position += (uint64_t(reader->record_high) << 32) | reader->record_low;
    reader->state->position_low = uint32_t(position);
    reader->state->position_high = uint32_t(position >> 32);
    int32_t status = read_u32(reader) == 0x02014b50u ? 0 : -103;
    // Version made by / needed are ignored, as are date, time, CRC,
    // disk number and both attributes. Every byte is still consumed.
    read_byte(reader); read_byte(reader); read_byte(reader); read_byte(reader);
    CentralRecord decoded;
    decoded.flags = read_u16(reader);
    decoded.method = read_u16(reader);
    read_u32(reader); // DOS time/date
    read_u32(reader); // CRC (its helper status is ignored by the original)
    decoded.compressed_size = read_u32(reader);
    decoded.uncompressed_size = read_u32(reader);
    uint32_t name_length = read_u16(reader);
    uint32_t extra_length = read_u16(reader);
    uint32_t comment_length = read_u16(reader);
    decoded.variable_length_sum = name_length + extra_length + comment_length;
    read_byte(reader); read_byte(reader); read_byte(reader); read_byte(reader);
    read_u32(reader); // external attributes
    uint32_t offset = read_u32(reader);
    if (status == 0) {
        if (record) *record = decoded;
        if (local_header_offset) *local_header_offset = offset;
    }
    return status;
}
