# Rhythm recovery evidence

Reference: Steam depot 351991 build 1687655 `Game.exe`, SHA-256
`2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2`.
Managed IL export `/var/home/afton/.dev/ReRiff/analysis/native-port/il/gaAudioAnalysis.il`, SHA-256
`ba9d07d073bbc3cbc656e93badcf2d7e15c12ba335ae15600c2bd3276db38114`,
and the corresponding ILSpy `Module.cs` are primary reconstruction evidence.
Offsets in the export are relative to each method header.

| Method | Token | RVA | Scope |
| --- | --- | --- | --- |
| analyse_rhythm_2013 | 0x06000EAF | 0x2c5124 | post-tracker output handling only |
| getBeatSpan | 0x06000EB1 | 0x2b8b78 | complete semantic reconstruction |
| adjustBpm | 0x06000EC6 | 0x2c1450 | complete semantic reconstruction |

The original 32-bit object stores BPM at +20, a vector of 12-byte Beat
records at +24, estimates at +36, BPM intervals at +48, trim start at +164,
and first beat at +200. Each Beat begins with its time; the other two float
fields are reset to zero by the doubling path. The wrapper creates the Essentia
standard `RhythmExtractor2013`, with `method=degara`, `minTempo=80`,
`maxTempo=208`, connects signal, bpm, ticks, confidence, estimates and
bpmIntervals, computes, and normalizes surviving ticks against the first one.
Confidence is a local and discarded. The C++ interface models only the
post-compute part; it does not create an algorithm, process audio, or reproduce
native ABI, allocation, exception and factory behavior. Existing Beat fields
survive resizing where the original vector retains elements. Doubling creates
new records and clears both remaining fields; the final inserted beat uses
half the previous interval, or 0.25 seconds for a single original beat.

## Validation

Host command (zlib development library required):

```
g++ -std=c++17 -Wall -Wextra -pedantic Decomp/recovered/rhythm/test_rhythm.cpp -lz -o /tmp/riff-rhythm-test
/tmp/riff-rhythm-test /tmp/opencode/redat-scan/DMLLSlzAhN_v18
```

The captured DAT SHA-256 is
`2efb9013e11fa25d2be0f38432482c60f684f409ad38cc63faab3a35c2abbda1`.
Test reads its 468 decimal-serialized beat times, preserves all 468 values
through `adjust_bpm`, and obtains 150.005676 BPM and 186.792923 seconds span.
The original runtime log `ReRiff-game.log` at 2026-11-30 22:44:52 records
tracker BPM 150.18630981445313, post-adjust BPM 150.00567626953125, 468 beats,
and last normalized beat 186.79292297363281. The DAT stores first_beat
0.371519 (runtime reference 0.371519268). The test also exercises synthetic
trim and normalization, and synthetic low-tempo doubling; these synthetic
cases have not been independently compared with original execution. DAT
numbers are rounded decimal inputs, so this is a sampled post-processing
check, not an exact tracker-output or whole-list audio reproduction test.

## Native investigation and unresolved

Original `.rdata` contains `RhythmExtractor2013` at VA 0x934160,
`OnsetDetection` at 0x93ddb0, and `BeatTrackerDegara` at 0x948cf4
(file offsets 0x532d60, 0x53c9b0, 0x5478f4 respectively). These are
factory-name string evidence, not recovered function ranges. The factory
registrations, native Degara and onset function entrypoints, and their actual
behavior remain unresolved. No native functions have been transcribed or
compiled and no section comparison was performed. Audio-to-ticks reproduction,
including the complete LiSA beat list from audio, remains unverified. The
capture test must not be used as evidence of that acceptance criterion.

Evidence tiers: compiler-built byte-matching source: none; assembly-reference:
none; behavior-validated source: sampled LiSA `adjustBpm` no-doubling path.
The remaining managed paths are IL-based reconstruction with synthetic checks,
not behavior-validated against original execution.
