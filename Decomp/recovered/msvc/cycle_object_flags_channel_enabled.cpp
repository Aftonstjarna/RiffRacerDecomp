// Object record from the original game.  Only the two fields this predicate
// touches are named; the layout around them is preserved with filler arrays
// because the original class identity is not recovered.
struct ObjectRecord
{
    unsigned char unknown_00[0x4C];   // +0x000
    unsigned int  channel_mask;       // +0x04C, one enable bit per channel
    unsigned char unknown_50[0x124];  // +0x050
    unsigned char flags;              // +0x174
    bool __fastcall channel_enabled(unsigned int channel) const;
};

// True only when flag bits 0, 1 and 2 are all set and the channel's bit is
// present in the mask.  Read only: no field is modified.
// The original shifts by the raw channel index and lets the x86 32-bit shift
// mask the count, so indices wrap modulo 32.
bool __fastcall ObjectRecord::channel_enabled(unsigned int channel) const
{
    if ((flags & 1) && (flags & 2) && (flags & 4) &&
        (channel_mask & (1u << channel)))
        return true;
    return false;
}
