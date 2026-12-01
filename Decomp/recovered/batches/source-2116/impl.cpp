#include "impl.hpp"

extern "C" int32_t RIFF_FASTCALL archive_read_le16(ArchiveReader* reader, uint32_t* result) {
    uint8_t byte;
    uint32_t low = reader->read_bytes(&byte, 1) == 1 ? byte : 0;
    uint32_t high = reader->read_bytes(&byte, 1) == 1 ? byte : 0;
    *result = low + (high << 8);
    return 0;
}
