// Histogram of occupied array slots by powers-of-two capacity.
// The table stores an array pointer at +0x0c and its signed element count at
// +0x1c. Each slot is {value, tag}; a nonzero tag marks an occupied slot.
// Bucket zero covers the first slot, then capacities 2, 4, 8, ... up to 2^26.
// Returns the number of occupied slots seen. The histogram is accumulated in
// place, so buckets not reached by the scan remain untouched.
struct Slot {
    unsigned value;
    int tag;
};

struct Table {
    unsigned reserved0[3];
    Slot* array;
    unsigned reserved1[3];
    int array_size;
};

int __fastcall candidate_fragment(Table* table, unsigned* histogram) {
    int total = 0;
    int first = 1;
    int bucket = 0;
    int limit = 1;

    for (; bucket <= 26; ++bucket, limit *= 2) {
        int count = 0;
        int last = limit;
        if (last > table->array_size) {
            last = table->array_size;
            if (first > last)
                return total;
        }
        for (; first <= last; ++first)
            if (table->array[first - 1].tag != 0)
                ++count;
        histogram[bucket] += count;
        total += count;
    }
    return total;
}
