class NarrowString {
    union Storage {
        char inline_buffer[16];
        char* heap_buffer;
    } storage;
    unsigned length;
    unsigned capacity;
public:
    void set_length(unsigned new_length);
};

void NarrowString::set_length(unsigned new_length)
{
    length = new_length;
    (capacity >= 16 ? storage.heap_buffer : storage.inline_buffer)[new_length] = 0;
}
