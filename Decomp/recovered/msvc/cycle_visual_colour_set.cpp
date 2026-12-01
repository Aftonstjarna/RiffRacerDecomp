struct Colour { float r, g, b, a; };
struct Visual {
    unsigned char reserved[0x90];
    Colour colour;
    unsigned char other[0xd0];
    volatile unsigned int flags;
    void setColour(const Colour *value);
};
void Visual::setColour(const Colour *value) {
    if (colour.r != value->r || colour.g != value->g ||
        colour.b != value->b || colour.a != value->a) {
        colour.r = value->r;
        colour.g = value->g;
        colour.b = value->b;
        colour.a = value->a;
        flags |= 0x100;
    }
}
