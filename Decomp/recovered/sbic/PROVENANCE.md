# SBic and section recovery

Status: semantic C++ reconstruction, behavior-validated for the eight SBic calls listed below. No compiled native byte comparison, assembly transcription, or matching-source claim. The section retry and post-processing implementations are source-evidenced but not yet independently behavior-validated. No original game data is included.

## Original evidence

Reference `/var/home/afton/.dev/RiffRacerOriginals/351991/1687655/Game.exe`, SHA-256 `2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2`. Ghidra exports `/var/home/afton/.dev/RiffRacer/analysis/ghidra/recovery/0x85*.txt` identify the following inclusive VA ranges. The hashes below cover the original file bytes in each inclusive range, using `.text` VA 0x401000 / file offset 0x400. The 0x85ea70 range includes any padding through 0x85ec4f.

| Function | VA inclusive | SHA-256 | First eight bytes |
| --- | --- | --- | --- |
| change search | 85d730–85db5c | 05b423cbd5b7b4d11157256c4e4934d1b6ca6fed9d0f21df40073ca3859f8358 | 55 8b ec 6a ff 68 18 b0 |
| compute | 85db60–85e608 | 87d17d76025d81f0021ecf453fb5fe679f9498549c4bd2b5f177ed9df18d2a05 | 55 8b ec 6a ff 68 5b b0 |
| configure | 85e610–85e865 | 8a32d118dcee7532095a4a93eab4019b0ede9a9859489d53f0a9b3422a45421e | 55 8b ec 6a ff 68 c0 b0 |
| delta BIC | 85e870–85ea6c | bbba68e1459a6eb724ed4a95c870b6603768fb9d77daf5b831d3f7b749479e6b | 55 8b ec 6a ff 68 f8 b0 |
| log determinant and following padding | 85ea70–85ec4f | 06c5af7b0abce7c3a550be887f2e74861d605f98b123b1e4ec954feb4e7a6dcf | 55 8b ec 6a ff 68 28 b1 |
| subarray | 85ec50–85ee01 | b683806a54e57f00beeacf164bfda3d577832774245a90a48926d5f45acb2da5 | 55 8b ec 83 ec 30 53 8b |

Despite the brief's label, 0x85d730 is the change search; it calls log-det at 0x85ea70. The latter's original SSE instructions were inspected with `objdump -d -Mintel --start-address=0x85ea70 --stop-address=0x85ec50 Game.exe`. The 0x85ebc5 bytes `f3 0f 5c c8` subtract covariance terms; 0x85ebf6 `f3 0f 58 45 e8` accumulates float results. Ghidra exports are research evidence, not byte-matched source. Export SHA-256 in address order above (excluding 85ea70): `ee804b6811867f5d72fa7c1f2df0352d117ac0dcf52d7a0f7c9a94ca869848d7`, `d78749e353405e7127ffbdbb2b08b8127dc72b07e7adaae4c35f41cbc0714ca7`, `d3684d2d207072333130bf9baab81a78dafbffc78276bd6ab2c4153ecad0f908`, `c480af5c44c9ef9db998810aa0cd31ba747d07de3d6e523c6e00d6bcf0591c63`, `043245ff5bccb032dd58a4d08f68f59659a4c08f07b81be766a9cb53a4c59beb`.

Managed primary evidence `/var/home/afton/.dev/ReRiff/analysis/native-port/il/gaAudioAnalysis.il` SHA-256 `ba9d07d073bbc3cbc656e93badcf2d7e15c12ba335ae15600c2bd3276db38114`, with ILSpy `Module.cs`: analyse_sections token `0x06000eae` RVA `0x2c753c`; snapSectionsToBars `0x06000ec1` RVA `0x2b8ed8`; measureSectionLoudness `0x06000ec2` RVA `0x2be580`. Caller IL offsets 0x21f–0x230 invoke bar analysis, snapping and loudness after analyse_sections. The vectors are row-major float32, 8 feature rows, including zero padding. Game configuration: size1=300, inc1=60, size2=160, inc2=16, minLength=(sampleRate >> 10)*6. Configuration object offsets are 0xac, 0xb4, 0xb0, 0xb8, 0xbc, 0xc0 respectively; 0xc4 holds twice the feature count. Source uses host vectors, not the original 32-bit TNT/vector ABI, and does not modify game state.

## Tests

`bash Decomp/recovered/sbic/test.sh` builds with `g++ -O2 -ffp-contract=off -std=c++17`, reads only external captures, prints the three requested lists, and checks all eight original segment lists using `diff`. The principal 8080-frame matrix SHA-256 is `869f41202a0065fd66cc1f5c2e0ac3d4405c4ad6be9e7d2f3b01a01b82a5389d`; its expected JSON is `73c0d0298b715af26a1fa273a6caba72050b194458397bcc0777890a6d00e7cf`. Additional matrices: 8861 frames `6880ec8066450594ee5b1e4f506c309d97a8d6e8764f35e1415bcefa56691c2d`, 1947 frames `bdab9ec9e8339da4f16e9ab795671f25559e358b4abb44f1772c69bc89670578`. Their JSON hashes respectively `ba3e0b1e73da5c5c8795b9c241437d7266b31d5f936b3d58bff30caa41c6d32b` and `266e83b3ec7da6e40d8e9b7e89c5e3fb4829d75aa400ab34f54c0d6bc4b715e4`. Samples tested cpw 5/10/7.5, 5/10 and 5/10/20 respectively. Captured data is not distributed.

## Unresolved

- Retry decisions, trimming, snapping, RMS-to-section conversion, rank normalization and tie behavior have not been exercised against captured beat and RMS inputs. `std::sort` tie ordering may differ from MSVC. Invalid input checks deliberately differ from original exception/undefined behavior; section snapping with no bar returns the original sentinel values. The portable implementation does not reproduce the original memory layout or exceptions.
- The original uses single-precision accumulations and its MSVC math library; numerical edge cases, degenerate features, very short matrices and arbitrary compiler/architecture settings are untested. Matches on these captures do not establish full behavioral parity.
- A fresh Ghidra export attempt using `flock /tmp/opencode/ghidra.lock bash Decomp/ghidra-export.sh 0x85E610 0x85DB60 0x85D730 0x85EC50 0x85E870` failed because Ghidra attempted to write `/home/afton/.config/ghidra/.../java_home.save` on a read-only filesystem. Existing preserved exports were used. No `.S` or MSVC ABI reconstruction is claimed.
