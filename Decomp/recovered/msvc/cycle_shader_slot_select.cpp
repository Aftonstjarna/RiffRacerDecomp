struct ShaderSlots {
    unsigned slots[230];
};
struct ShaderSelector {
    unsigned char unknown0[0xe18];
    ShaderSlots *slots;
    unsigned char unknown1[0x2862 - 0xe1c];
    unsigned char first_override;
    unsigned char second_override;
    unsigned select(unsigned index);
};
unsigned ShaderSelector::select(unsigned index) {
    if (first_override)
        return slots->slots[228];
    if (second_override)
        return slots->slots[229];
    return slots->slots[index];
}
