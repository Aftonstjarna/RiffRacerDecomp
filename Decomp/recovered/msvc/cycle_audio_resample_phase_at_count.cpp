struct AudioState {
    char reserved0[0x4ba0];
    volatile int rate;
    char reserved1[0x148];
    int step;
    int __fastcall phase_at_count(int count);
};
int __fastcall AudioState::phase_at_count(int count) {
    int phase = 0x4000;
    if (count > 0) {
        int increment = step * rate;
        do {
            phase += increment;
            phase -= (phase / 0x8000) * 0x8000;
        } while (--count);
    }
    return phase;
}
