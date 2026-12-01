#include "impl.hpp"

// Game.exe VA 0x560cb0..0x560d8f; callers 0x55e99e and 0x55efc8.
// A later worker procedure begins at 0x560d90 despite the registry extent.
bool RIFF_STDCALL archive_member_verify(ArchiveMember* member) {
    uint32_t sum = 0;
    ArchiveReader* reader = member->reader;
    if (!reader) return false;

    reader->record_low = reader->central_offset;
    reader->record_high = 0;
    reader->current_index = 0;
    int32_t status = archive_read_central_record(reader, &reader->record,
                                                  &reader->local_header_offset);
    reader->current_valid = status == 0;
    while (status == 0) {
        uint32_t value = 0;
        reader = member->reader;
        if (reader && reader->current_valid) {
            uint64_t position = (uint64_t(reader->base_high) << 32) | reader->base_low;
            position += (uint64_t(reader->record_high) << 32) | reader->record_low;
            position += 16;
            reader->state->position_low = uint32_t(position);
            reader->state->position_high = uint32_t(position >> 32);
            archive_read_le32(reader, &value);
        }
        sum += value;
        reader = member->reader;
        if (!reader) return false;
        if (!reader->current_valid) return sum == member->expected_sum;
        uint32_t next = reader->current_index + 1u;
        if (next == reader->entry_count) return sum == member->expected_sum;
        reader->current_index = next;
        // The 46 + length addition wraps as a 32-bit expression before the
        // result is added to the 64-bit record offset.
        uint32_t step = reader->record.variable_length_sum + 46u;
        uint32_t old = reader->record_low;
        reader->record_low += step;
        reader->record_high += reader->record_low < old;
        status = archive_read_central_record(reader, &reader->record,
                                              &reader->local_header_offset);
        reader->current_valid = status == 0;
    }
    // -100 is the library's end-of-list status; other parser errors fail.
    return status == -100 && sum == member->expected_sum;
}
