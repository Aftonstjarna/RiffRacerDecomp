// Exchanges the 16 bytes of two buffers as eight 16-bit words.
// The original uses the Microsoft __fastcall convention: first in ECX,
// second in EDX. Equal buffers are ignored, and the forward word-by-word
// order preserves the original behavior for overlapping buffers.
void __fastcall swap_16_bytes(unsigned short* first, unsigned short* second) {
    if (first == second)
        return;

    unsigned short* const end = first + 8;
    for (unsigned short* left = first, *right = second; left != end; ++left, ++right) {
        const unsigned short saved = *left;
        *left = *right;
        *right = saved;
    }
}
