class SecondaryInterfaceOwner {
    unsigned char preceding_fields[0x26c];
    unsigned char secondary_interface;
public:
    void *get_secondary_interface();
};

void *SecondaryInterfaceOwner::get_secondary_interface() {
    return &secondary_interface;
}
