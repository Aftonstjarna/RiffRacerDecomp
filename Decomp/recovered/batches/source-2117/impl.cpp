#include "impl.hpp"

extern "C" int32_t RIFF_FASTCALL archive_read_le32(ArchiveReader* reader, uint32_t* result) {
    uint8_t byte;
    uint32_t b0 = reader->read_bytes(&byte, 1) == 1 ? byte : 0;
    uint32_t b1 = reader->read_bytes(&byte, 1) == 1 ? byte : 0;
    uint32_t b2 = reader->read_bytes(&byte, 1) == 1 ? byte : 0;
    uint32_t b3 = reader->read_bytes(&byte, 1) == 1 ? byte : 0;
    *result = b0 + (b1 << 8) + (b2 << 16) + (b3 << 24);
    return 0;
}
