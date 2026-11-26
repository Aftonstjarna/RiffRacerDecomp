// VA 0x44F0C0: method of the secondary interface (at complete-object +0x10).
// The following artist buffer begins at secondary-interface offset 0x26C.
struct SecondaryInterface {
    unsigned char state[0x16C];
    char title[0x100];
    char artist[0x100];

    char* getTitle();
};

char* SecondaryInterface::getTitle() {
    return title;
}
