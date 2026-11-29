struct Record {
    unsigned char reserved[16];
    unsigned char flag10;
};

struct Handle {
    Record* record;
    bool flag10_present() const;
};

bool Handle::flag10_present() const {
    return record && record->flag10 != 0;
}
