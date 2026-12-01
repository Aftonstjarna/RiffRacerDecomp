class Bitstream {
    unsigned char reserved[0x4d4c];
    int bitOffset;
    const unsigned char* cursor;
public:
    unsigned read16();
};
unsigned Bitstream::read16() {
    const unsigned char* p = cursor;
    unsigned value = ((unsigned)p[0] << 16) | ((unsigned)p[1] << 8) | p[2];
    value = (value << bitOffset) & 0xffffff;
    bitOffset += 16;
    cursor += bitOffset >> 3;
    bitOffset &= 7;
    return value >> 8;
}
