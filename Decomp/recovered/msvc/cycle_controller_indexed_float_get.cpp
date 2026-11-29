class Controller {
    unsigned char unknown[0x38];
    // Two adjacent values are initialized and updated at offsets 0x38 and 0x3c.
    float values[2];
public:
    float get(int index);
};

// The caller supplies an index in the range 0..1; the original has no check.
float Controller::get(int index) {
    return values[index];
}
