# Degara and onset recovery evidence

Original: `/var/home/afton/.dev/RiffRacerOriginals/351991/1687655/Game.exe`,
SHA-256 `2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2`.
Managed evidence: `/var/home/afton/.dev/ReRiff/analysis/native-port/il/gaAudioAnalysis.il`,
SHA-256 `ba9d07d073bbc3cbc656e93badcf2d7e15c12ba335ae15600c2bd3276db38114`,
method `analyse_rhythm_2013`, token `0x06000eaf`, RVA `0x2c5124`.
IL offsets are method-header-relative. Offsets 0x2c–0xa4 construct the
`RhythmExtractor2013` factory request with `method=degara`, `minTempo=80`,
`maxTempo=208`. The existing `../managed/rhythm.cpp` covers only the
post-compute portion, as documented in `../rhythm/PROVENANCE.md`.

## Native map and limits

`objdump -d -Mintel Game.exe` on the hashed original yields these specific
instruction references. VAs are absolute image addresses; instruction ranges
are inclusive and are not function bounds.

| VA range | Bytes | Observation |
| --- | --- | --- |
| 0x8385cf–0x8385d3 | `68 f4 8c 94 00` | Pushes `BeatTrackerDegara` string VA 0x948cf4. At 0x8385f5 calls 0x8387f0 with factory pointer in ECX and string address pushed. Result at 0x8385fa stored at object +0x254. |
| 0x8897de–0x8897e2 | `68 f4 8c 94 00` | Pushes same string. Function prologue begins at 0x889790, reads ECX as an object pointer, and call 0x8387f0 at 0x88981b stores result at object +0xac. |
| 0x889bf2–0x889bf6 | `68 b0 dd 93 00` | Pushes `OnsetDetection` string VA 0x93ddb0; the following code constructs a string and obtains the same factory pointer. In Ghidra function 0x889a30–0x88a1ee, not 0x889790. |
| 0x83dd98–0x83dd9c | `68 60 41 93 00` | Pushes `RhythmExtractor2013` string VA 0x934160; call at 0x83ddd0 to 0x8387f0 stores returned pointer at object +0x7c. |

Other direct references to onset string include 0x7d104a, 0x7d1b24,
0x7d1b7b, 0x8ac4b3, 0x8ac510, 0x8ac56d, 0x8b4ec7, 0x8b4f05,
0x8c1988, and 0x8c19df. These are leads, not established registrations
or tracker/onset compute entry points. The observed ECX and stack use is
local call-site evidence only, not a complete ABI specification.

Ghidra exports used the serialized `Decomp/ghidra-export.sh` with a writable
configuration and cache under `/tmp/degara-ghidra-home`; the script checked
the original executable hash. Ghidra body ranges are inclusive:

| Entry and body | Evidence and interpretation |
| --- | --- |
| 0x7f2c60–0x7f2cc4 | Factory callback candidate allocates 0x10c bytes and calls 0x8884b0; registration binding remains unresolved. |
| 0x8884b0–0x8886a2 | Constructor installs standard BeatTrackerDegara vtable at 0x9572e0, initializes signal/ticks and calls 0x889790. At 0x8884e8 bytes `c7 07 e0 72 95 00`; ECX is object pointer. |
| 0x889790–0x889a28 | Graph setup obtains BeatTrackerDegara through factory 0x8387f0, stores at +0xac, connects `signal` and `internal.ticks`; caller 0x8884b0. |
| 0x889a30–0x88a1ee | Graph setup obtains OnsetDetection; caller 0x888ec0. |
| 0x8382c0–0x8387e3 | Factory request for BeatTrackerDegara at 0x8385cf. |
| 0x83dcf0–0x83e4f0 | Factory request for RhythmExtractor2013 at 0x83dd98. |
| 0x8387f0–0x838bdb | Shared factory lookup/creation path. |
| 0x888bc0–0x888d1e | Tracker vtable slot +0x14 checks bindings, invokes graph operations and accesses `internal.ticks`. Candidate compute bridge; algorithm internals are elsewhere. |
| 0x888d30–0x888eb8 | Vtable slot +0x0c handles minTempo/maxTempo parameters. |

Vtable 0x9572e0 contains little-endian pointers 0x888b60, 0x88a1f0,
0x77a7c0, 0x888d30, 0x77a740, 0x888bc0, 0x88a540. Other slot meanings
are unresolved. Ghidra exports are leads, not an assembly comparison.
Export SHA-256 for 0x889790: `7462b4ad95bb2397b0493111043d77bf7fba7690b152e7189b3c6fc549a28825`;
0x8884b0: `763ff386a9674baaf81a8a17621f79df15e497412c967c4383594f8b46b94bd3`;
0x889a30: `a8d1db520f1286b7b2f6318bb12b779db2a2e2ae76af453fe8ba279e3b2c220a`.
No native transcription or compiled comparison was produced.

## Captured final-list checks

`test_final_beats.cpp` reads external captures and feeds their already-final
beat records to the existing `adjust_bpm` reconstruction. Run:

```
g++ -std=c++17 -Wall -Wextra -pedantic Decomp/recovered/degara/test_final_beats.cpp -o /tmp/degara-final-check
/tmp/degara-final-check /var/home/afton/.local/share/Steam/steamapps/common/'Riff Racer'/analysis-dump/final-20261130*.txt
```

| Capture | SHA-256 | Count | First beat | Recomputed BPM | Captured BPM |
| --- | --- | ---: | ---: | ---: | ---: |
| `final-20261130T224452552Z.txt` | `9bafe4ba9e9c5694c0a92ff8e48203cf6d1e054f227c5b63ca0b53d3453b8437` | 468 | 0.371519268 | 150.005676 | 150.005676 |
| `final-20261130T224512649Z.txt` | `9dad4a188b1af4532adf00881883b2591a6798ee945c839c1b879395d6782870` | 146 | 0.441179127 | 196.887939 | 196.822937 |
| `final-20261130T224544004Z.txt` | `58f4a72a9e58a1724ac05320627d10dc518d2d563761839539d2fc24ba836d72` | 406 | 0.522448957 | 118.733116 | 118.733116 |

All records retain their input time and volume in the no-doubling path. The
test intentionally checks the 146-beat discrepancy rather than silently
accepting it as parity. These are final lists, not raw tracker outputs; they
do not validate tick generation, trimming, or the time at which BPM was
calculated. Decimal serialization and subsequent processing may matter. The
first-beat fields are reported, not reconstructed from tracker ticks.

## Unresolved and evidence tiers

Factory registration bindings, streaming tracker and onset compute entry points,
full ABIs and Degara internals remain unresolved.
The source of the 146-beat tempo discrepancy is unresolved. Audio-to-tick
validation requires the game's decoder and a suitable original tracker oracle;
none was performed. No native source or assembly-reference transcription was
produced; no compiled full-section or full-executable comparison was performed.
Compiler-built byte-matching source: none. Assembly reference: none. The
existing `adjust_bpm` no-doubling source has sampled post-processing checks;
the three final-list checks above do not establish native tracker behavior.
