// Resampling helper: advances the 15-bit fixed-point resample phase over
// "count" input samples and returns the number of whole output frames
// produced.  Original ABI is a __fastcall member function: the state object
// arrives in ECX, the input count in EDX, and the result is returned in EAX.

struct AudioResampler
{
    unsigned char reserved0[0x4ba0];               // unrelated state, untouched
    int rate;                                      // 0x4ba0: phase step per input sample
    unsigned char reserved1[0x4cec - 0x4ba0 - 4];  // unrelated state, untouched
    int blockSize;                                 // 0x4cec: max input samples per step

    int __fastcall OutputCount(int count);
};

int __fastcall AudioResampler::OutputCount(int count)
{
    int total = 0;
    int phase = 0x4000;
    int block = this->blockSize;

    // Non-positive requests produce no output and need no phase update.
    if (count <= 0)
        return 0;

    do
    {
        int n = count > block ? block : count;

        phase += this->rate * n;

        int out = phase / 0x8000;
        total += out;
        phase -= out * 0x8000;

        count -= n;
    } while (count > 0);

    return total;
}
