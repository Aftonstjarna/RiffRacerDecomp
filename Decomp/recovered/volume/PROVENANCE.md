# Volume analysis recovery

## Evidence and scope

`gaAudioAnalysis.analyse_volume`, managed token `0x06000EB2`, RVA `0x2c566c`; offsets below are relative to the method header in `/var/home/afton/.dev/ReRiff/analysis/native-port/il/gaAudioAnalysis.il` (SHA-256 `ba9d07d073bbc3cbc656e93badcf2d7e15c12ba335ae15600c2bd3276db38114`). ILSpy `Module.cs` provides a second readable view. Original `Game.exe` SHA-256 verified as `2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2`. This is a readable managed-behavior reconstruction, not matching IL or native code. No compiled executable or section byte comparison was made.

The method constructs Essentia FrameCutter (IL `000c`–`00a1`) with frameSize `s_requiredSampleRate / 4` = 11025, hopSize `s_rmsHopSize` = 256; static field tokens `0x04000E62`, `0x04000E69` have bytes `44 ac 00 00`, `00 01 00 00` respectively. RMS is created at `011c`–`0135`. FadeDetection parameters at `014f`–`01f5` are frameRate 44100/256 = 172.265625, cutoffLow **0.2**, cutoffHigh **0.85**, minLength **3.0**. The brief's suggested low=0.85/high=3.0 is inconsistent with the argument pairs in the original IL.

The original clears the RMS vector at object +96, computes RMS per frame and scans against `float(sqrt(float(pow(10,-5))))` (roughly 0.0031622776). At `041c` onward it sets +164 to -1 and +168 to the original duration at +16. The first frame at or above threshold sets +164 to the accumulated time. Each active-to-inactive transition assigns +168 that frame's accumulated time and records its index; if the final frame is active it assigns the time *after* the last frame and the frame count. Each increment rounds to float: `time = float(double(time) + double(float(256.0/44100.0)))`. This rounding matters on long tracks. RMS entries at and after the recorded last index are erased; PCM entries at and after `int(double(end)*44100.0f)` are erased if that index is less than PCM size. There is no leading PCM trim; +164 is an activity marker. FadeDetection processes the truncated RMS vector, and its fade-in/out spans append to vectors at +60/+72; each span end is capped to +168, while its start is unchanged. Existing fade vectors are not cleared here.

## Reproduction

`bash Decomp/recovered/volume/check-captures.sh /var/home/afton/Music/Aftonstjarna` uses host `g++` and `ffmpeg`, extracts FLAC channel 0, decodes/resamples to 44100 Hz float and sends it to `check.cpp`. The harness models centered 11025-sample zero-padded frames at 256-sample spacing, calculates RMS and runs the recovered scan. It substitutes an empty FadeDetection callback, so it does **not** validate fade spans. Frame padding, RMS arithmetic, and decoder parity are tested only indirectly by the activity boundaries. It does not store audio or feature data.

The 224-byte object hex in the three game dumps provides the precise binary floats at +164 and +168, not just their rounded printed values. Observed differences below are computed against those binary floats; all are exactly zero. Raw duration also matches each dump when represented as float. Sample counts below are derived from the ffmpeg decode and recovered trim expression; the game dump does not independently capture the original raw or retained vector sizes.

| Capture | decoded samples | +164 start | +168 end | retained | removed | retained RMS frames | start/end float difference |
|---|---:|---:|---:|---:|---:|---:|---|
| LiSA | 8400242 | 0.23219947516918182 | 187.5162811279297 | 8269467 | 130775 | 32312 | 0 / 0 |
| Cult of Luna | 1991556 | 0.03482993319630623 | 45.1044921875 | 1989108 | 2448 | 7770 | 0 / 0 |
| Kansas | 9202201 | 0.08707482367753983 | 205.6418914794922 | 9068807 | 133394 | 35438 | 0 / 0 |

Capture provenance, files under `/var/home/afton/.local/share/Steam/steamapps/common/Riff Racer/analysis-dump/`:

- `final-20261130T224452552Z.txt`: SHA-256 `9bafe4ba9e9c5694c0a92ff8e48203cf6d1e054f227c5b63ca0b53d3453b8437`; LiSA FLAC SHA-256 `8ba8acf067a9ef1ec01220b9cc7e812f0b61694dfd5b16b688662f36d879b62e`.
- `final-20261130T224512649Z.txt`: SHA-256 `9dad4a188b1af4532adf00881883b2591a6798ee945c839c1b879395d6782870`; Cult FLAC SHA-256 `ba9791aa6770d0639b854a09265f407c9718988b9b60dd5879f3ee63216d6ee4`.
- `final-20261130T224544004Z.txt`: SHA-256 `58f4a72a9e58a1724ac05320627d10dc518d2d563761839539d2fc24ba836d72`; Kansas FLAC SHA-256 `a792d4ade5a4c4893eb36a37d8dc563a8818c0b4bc93788314966f22ff0602e1`.

`logs/ReRiff-game.log` picker records identify the three source paths and `/tmp/opencode/redat-consistency/report.txt` associates those files with the dumps. No sample-by-sample game-decoder PCM capture is available, so equal duration and threshold crossing do not establish decoder equality.

## Unresolved

Original Essentia FrameCutter, RMS and FadeDetection native bodies/defaults have not been independently transcribed or compared. The centered-frame harness is an experimentally validated model for these boundaries, not proof of every frame, RMS value, final-frame rule, or fade span. FadeDetection itself is an explicit callback dependency in the reconstruction and its output remains unvalidated. The all-silent original leaves the last index at -1 before constructing an erase iterator; the reconstruction throws instead of reproducing undefined behavior. Empty input, pathological duration and out-of-range trim indices are untested. The model uses C++ objects rather than the original 32-bit object ABI and does not reproduce Essentia factory allocation or exceptions.
