# Volume and bar recovery: partial

Evidence: original `Game.exe` SHA-256 `2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2`; managed IL export `/var/home/afton/.dev/ReRiff/analysis/native-port/il/gaAudioAnalysis.il` SHA-256 `ba9d07d073bbc3cbc656e93badcf2d7e15c12ba335ae15600c2bd3276db38114`, and ILSpy `/var/home/afton/.dev/ReRiff/analysis/native-port/decompiled/Module.cs`. IL offsets in export are method-header-relative. This is readable C++ reconstruction, not original ABI or a byte-matching rebuild. No native assembly has been recovered here.

| Method | Token | RVA | Status |
|---|---|---|---|
| analyse_volume | 06000EB2 | 2C566C | examined; not implemented |
| writeBeats | 06000EB3 | 2B8BC8 | examined; not implemented |
| writeBeatSpanVols | 06000EB4 | 2B8C2C | examined; not implemented |
| writeBars | 06000EB5 | 2B8C94 | bar selection reconstructed |
| writeTrackInfo | 06000EB6 | 2BF580 | examined; not implemented |
| writeSections | 06000EB7 | 2B8D24 | examined; not implemented |
| writeJson | 06000EB8 | 2BF668 | examined; not implemented |
| measureBeatTransientVols | 06000EBA | 2B8DE4 | reconstructed; not oracle validated |
| normaliseBeatVols | 06000EBE | 2BE440 | reconstructed; not oracle validated |
| estimateBarGrid | 06000EBF | 2BF6A0 | reconstructed; not oracle validated |
| analyse_bars | 06000EC0 | 2BFA5C | reconstructed; not oracle validated |
| snapSectionsToBars | 06000EC1 | 2B8ED8 | captured final grid checked |
| measureSectionLoudness | 06000EC2 | 2BE580 | reconstructed; not oracle validated |
| measureBeatSpanVols | 06000EC3 | 2BE840 | reconstructed; synthetic check only |

Original Beat layout: 12 bytes, time/transient/span floats at offsets 0/4/8. Section: 12 bytes, start/loudness floats and beat int at 0/4/8. Time-to-frame uses 44100 Hz, hop 256 and floor(frame + 0.5). Transient calculation's division and square root are inside each of the 15 iterations. Section loudness sorts by measured RMS, assigns equally spaced ranks scaled by `(max-min)/(max(max,0.3)-min)`, then sorts by beat. Beat span volumes use `(rms-min)/(max(max,0.3)-min)`. The portable representation is not ABI compatible; it rejects negative frame access and invalid grid values rather than reproducing unsafe memory access or nontermination. Sorting ties may differ from the original MSVC sort; float results and edge cases, including zero denominators, are not fully verified.

Original writer uses beat times and beat span volumes, with every `time_signature`th beat from `first_bar` for bars. It writes `track` fields and section start, loudness, next-start-derived duration and beat, then `writeJson` invokes those writers. The stream's cache writer and screen/audio-manager calls have not been reconstructed. The external `/var/home/afton/.dev/ReRiff-DAT/docs/DAT-FORMAT.md` describes the `_v18` envelope; that description is a lead, not an implementation or independent proof here.

## Validation

Host command:

```
g++ -std=c++17 -Wall -Wextra -pedantic Decomp/recovered/volume-bars/test_volume_bars.cpp -o /tmp/trackgen-volume-bars-test
/tmp/trackgen-volume-bars-test '/var/home/afton/.local/share/Steam/steamapps/common/Riff Racer/analysis-dump/final-20261130T224452552Z.txt'
```

Output: `synthetic checks and captured grid: 468 beats, 117 bars, 7 section starts`. Captured dump SHA-256 `9bafe4ba9e9c5694c0a92ff8e48203cf6d1e054f227c5b63ca0b53d3453b8437`. This tests that the final already-snapped section starts and beat indices remain fixed and that bar selection produces 117 entries; it does not independently regenerate the grid phase. A constant RMS synthetic case checks span normalization. Captured DAT `/tmp/opencode/redat-scan/DMLLSlzAhN_v18` SHA-256 `2efb9013e11fa25d2be0f38432482c60f684f409ad38cc63faab3a35c2abbda1` was identified but not used as a calculation oracle.

## Unresolved

The final dump supplies output beat volumes and section loudness but not the input RMS stream. No audio or captured RMS input was established here, so the requested independent reproduction of those values is outstanding. `analyse_volume` needs original Essentia FrameCutter/RMS/FadeDetection behavior, trimming and original audio comparison. Full serialization, cache writer and invocation recovery remain outstanding. No compiler-built matching, assembly-reference, or broad behavior-validation claim is made.

## Targeted validation update

See `VALIDATION.md` for reproducible host commands, all 25 DAT hashes/results, captured LiSA output comparisons, synthetic snap/rank tests, and the Sv7OljraqJ discrepancy. Bar selection is behavior-validated given stored phases; phase estimation and captured RMS-to-volume calculation remain unresolved. The synthetic tie test follows the IL but does not establish captured original tie behavior. No byte-matching or native assembly credit is claimed.
