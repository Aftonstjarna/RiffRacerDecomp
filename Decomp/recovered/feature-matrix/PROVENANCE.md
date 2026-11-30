# Feature matrix recovery

Status: behavior-validated specialization; no native byte-match or assembly-reference claim. The C++ is an independent numerical reconstruction, not a transcription of native implementations or the original managed ABI. No full-section or executable comparison was performed.

## Original evidence

* Preserved `Game.exe` SHA-256 `2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2`.
* `gaAudioAnalysis.generateFeatureMatrix`, managed token `0x06000EA8`, RVA `0x2c6d8c`; IL export `analysis/native-port/il/gaAudioAnalysis.il` SHA-256 `ba9d07d073bbc3cbc656e93badcf2d7e15c12ba335ae15600c2bd3276db38114`. IL offsets below are relative to the method header. The method creates FrameCutter at 0x005c–0x0076 with frameSize and hopSize, Windowing at 0x014d–0x017d with type `blackmanharris62`, Spectrum at 0x01ce–0x01e0, and MFCC at 0x0306–0x0318, using factory token `0x06000F83` and create tokens `0x06000F87`, `0x06000F88`, `0x06000F89`. It connects the corresponding vector ports and calls their virtual compute methods at 0x0416–0x044f, copying the coefficient rows to the caller's matrix at 0x0454–0x048b. The caller supplies 2048 and 1024 (ILSpy Module.cs, `analyse_sections`). The first `this` argument, C++/CLI vector and TNT matrix layouts, object lifetime, factory initialization and exception behavior are not reproduced by this API.
* Captured matrix `/tmp/opencode/redat-sbic-vectors/features-8x8080.f32` SHA-256 `869f41202a0065fd66cc1f5c2e0ac3d4405c4ad6be9e7d2f3b01a01b82a5389d`; `/tmp/opencode/redat-sbic-vectors/SPEC.md` describes the capture and parameter findings. This is external derived data, not committed. The input FLAC SHA-256 is `8ba8acf067a9ef1ec01220b9cc7e812f0b61694dfd5b16b688662f36d879b62e`. The external `verify_pad2.py` identifies the captured trimmed length as 8,269,467 channel-0 samples. Trim selection itself is outside this group's scope.

## Reproduction

The following commands use the available host toolchain because `distrobox list` failed before entry: Podman reported `set sticky bit on: chmod /run/user/1000/libpod: read-only file system`. No container build was possible in this sandbox. Run from the repository root:

```sh
ffmpeg -v error -i '/var/mnt/8TB-HDD/Music/Local/LiSA/REALiZE/LiSA - REALiZE.flac' -af 'pan=mono|c0=c0' -f f32le -acodec pcm_f32le /tmp/trackgen-feature-channel0.f32 -y
head -c 33077868 /tmp/trackgen-feature-channel0.f32 > /tmp/trackgen-feature-trim.f32
g++ -O2 -std=c++17 Decomp/recovered/feature-matrix/compare.cpp -o /tmp/trackgen-feature-compare
/tmp/trackgen-feature-compare /tmp/trackgen-feature-trim.f32 /tmp/opencode/redat-sbic-vectors/features-8x8080.f32
```

Trimmed float32 input SHA-256 `0f70e2ad41b0448a22979902bc7a0ea41ece428a1328a8cda37ef91ad91b1f57`. Output: `samples=8269467 frames=8080 analysed=8077 max=0.000366210938 mean=4.24536329e-05 tail_max=0`. Errors are absolute across all eight rows; tail compares all three zero columns. The harness returns failure when the max exceeds 0.001, padding differs, or dimensions differ.

## Differences and unresolved

The implementation specializes to 44100 Hz, 2048/1024 and eight coefficients; it neither decodes audio nor derives the trim point. Numerical FFT and filter calculations use double precision with float input/window/output, unlike the original native implementations; parity on one capture does not prove identical behavior for arbitrary inputs, rates, sizes, non-FLAC channels, silence near the dB threshold, malformed data, or exact frame boundaries. Parameter validation and allocation/exception side effects are not recovered. The original factory registrations and native VA ranges for FrameCutter, Windowing, Spectrum/FFT, MFCC, MelBands and DCT remain unresolved; no assembly or MSVC source is asserted. The internal MelBands and DCT connection is supported by the capture's numerical behavior, not independently traced to original native code here. An actual full-section comparison is required for any native byte-matching claim.
