# Bar and loudness validation

Primary evidence: original `Game.exe` SHA-256 `2d1af8a01ec6b1e3477ff6dbe4a44895828e2ac71449344fec9d7d99e87a58e2`; IL export hash `ba9d07d073bbc3cbc656e93badcf2d7e15c12ba335ae15600c2bd3276db38114`. `writeBars` token `06000EB5`, RVA `2B8C94`; `analyse_bars` `06000EC0`, `2BFA5C`; `snapSectionsToBars` `06000EC1`, `2B8ED8`; `measureSectionLoudness` `06000EC2`, `2BE580`; `measureBeatSpanVols` `06000EC3`, `2BE840`. IL offsets below are method-header-relative. This is behavioral reconstruction, not a byte-matching build.

Run from repository root on host, with the fixture paths in `validate_stock.py` available:

```sh
g++ -std=c++17 -Wall -Wextra -pedantic Decomp/recovered/volume-bars/test_volume_bars.cpp -o /tmp/trackgen-volume-bars-test
/tmp/trackgen-volume-bars-test '/var/home/afton/.local/share/Steam/steamapps/common/Riff Racer/analysis-dump/final-20261130T224452552Z.txt'
python3 Decomp/recovered/volume-bars/validate_stock.py
```

`bundled_pairs.tsv` SHA-256 `dfdb68c2dcd3ab5902d7c85fed31bd97d5f3f5cb45a42c1a98cb18d9519800fc` supplies the 25 cache paths. The script decompresses each DAT analysis, compares each JSON bar to `beats[first_bar::time_signature]`, and feeds those values to the compiled C++ `write_bars`, comparing all results as floats. All 25 pass; phase values 0, 1, 2, 3 are represented, with signature 4 throughout. This validates selection given the stored phase; it does not validate `estimate_bar_grid` or `analyse_bars` phase estimation.

| DAT ID | Beats | first_bar | signature | bars | DAT SHA-256 |
| --- | ---: | ---: | ---: | ---: | --- |
| 17SJWbBsrv | 601 | 0 | 4 | 151 | 5af8dd708bcbd279844e4c881ace8ba660d10f603c1b2d0660dc863f06a4e2cc |
| 5Uq3G2DQT6 | 568 | 0 | 4 | 142 | 9576fa138a15d9b05fb73c0b48445c76ef0fe83864be8a47058ebcb970e7588f |
| 9D0SSGBDyi | 435 | 0 | 4 | 109 | 936bcf7cfe0655c21ebefe66c1333c49b4324511d195a20b1eda91a6d453467a |
| e6GAMllYN9 | 526 | 1 | 4 | 132 | 67f0a69cd0cf015ce8dad4d561a989cca4706c2d0b36304dd2097f75ec3f243b |
| fzqzpYuuUP | 429 | 0 | 4 | 108 | 664ad85a9657c7abf86c50ca0a221923e4e4972d4a37593c131777574ecdba89 |
| HoMlqqA6tu | 610 | 0 | 4 | 153 | bb9a6c1b4df573ff78a93783f13758796d3928d9d0d9cec59892efb04ea272c0 |
| jgZi5dEeSH | 510 | 3 | 4 | 127 | fb3d936e3f5d31ac2156daf4b52a92c354726f61fdbbf69f5271413a7939ac03 |
| L2PNNhnq1p | 818 | 2 | 4 | 204 | 5d89438b05cc2f29cd8d9dff5ed2fedbfb30bb40ff0b731cdd2c44b6d9481d25 |
| NhP3M2jPkp | 519 | 0 | 4 | 130 | aa9554851a853d1a619872b99288dd51eb25bd7b066643dcff82fd934c075f05 |
| q3NxbD96of | 467 | 1 | 4 | 117 | fcf02ad27fa3b3aab0c9329b0423d0fcd5450941894262fbc4409ce366a2b473 |
| QneBq7MD6B | 977 | 0 | 4 | 245 | b1722bbad93ba433a13be400f6b50f3e07f5b8a77b0e5a86bcca55b35e761e80 |
| rZNhZXAv9Z | 483 | 0 | 4 | 121 | 97fcb18dca88529ae6384fef223e89379099ab91edfcba8eb15a2cbf6a0d1ddd |
| Sv7OljraqJ | 610 | 3 | 4 | 152 | d13be1ed539990c42796ad4813a9c831c9e7f7258ad84e6271d77cc118ef461c |
| XW8XdL683M | 546 | 1 | 4 | 137 | 5b06c3b77b43ff71d58f4da858435c5039131298e331048faeef5e4981c24ee6 |
| xyV5vTIwIq | 442 | 3 | 4 | 110 | 7da53e4a384485b7a8b23788e8fdf8396b66ccd71b93047d711eaf9965b46c34 |
| 2dTFp983bD | 614 | 0 | 4 | 154 | 744722ea5877a9a3ed9da34b9b4d390ee0486f78832af6f4421fcc6191666188 |
| 9a1lL8ibdr | 714 | 0 | 4 | 179 | 52e7e223a46a895f67d69b064da0d1ec27e663ff662103daadfc83c40290e246 |
| cZxuYJLn2j | 620 | 0 | 4 | 155 | 7bc985190ab8b3de481bc3c0f7c14af3f718cba09523267ef588d147cf32643d |
| ddfC1sGUij | 748 | 1 | 4 | 187 | 5c6d653d82a6313fd1bf253b4fea59731a763e8583ec05fc94258f029973c69c |
| ewO0G9SVKh | 456 | 3 | 4 | 114 | c89ee953607c1e230d0c6b1ec9ee923209a55fecfdb81b5dadd8103f3895f8c8 |
| FvRUULAK2c | 784 | 0 | 4 | 196 | 7ae0e869972d574ce7e72a4ccb10c3a85a9a05a214840d165bb34cf90e09cd35 |
| fx27burKl9 | 641 | 3 | 4 | 160 | f1358debbe3f60504c55c224a7c2e84a5344cf29f38a49935b0a6498b208f3ce |
| mM3RdaRFyB | 398 | 2 | 4 | 99 | 3c3c2f2cc2cd04201d622ba3014dae59839cf5d6e4e8b02fdefe80ed9a6d49ce |
| oy4FRznmB6 | 366 | 1 | 4 | 92 | 4b3be39a297202d60a94ec4a1dc0cdf0583e5cee4e66dc094d94954c2daa4b67 |
| SuYRGEvR5e | 359 | 3 | 4 | 89 | a3bd3982c3dafcbcfa48099fabf63b31addc5a76bad565bcabd0f15262ff4485 |

## Snap and tie behavior

The LiSA dump SHA-256 `9bafe4ba9e9c5694c0a92ff8e48203cf6d1e054f227c5b63ca0b53d3453b8437` contains 468 beats, first_bar 0, signature 4, 117 bars and seven already-snapped sections. Their starts are `[0, 41.586937, 99.18404, 121.579681, 129.602173, 150.384033, 169.575317]`, with beat indices `[0, 104, 248, 304, 324, 376, 424]`. The compiled test verifies that snapping preserves each start and index; the first section is skipped, as in IL. These final values do not independently test original pre-snap boundaries. The test also uses synthetic bars at 0, 4, 8 with sections at 2 and 6: the earlier bar wins and the beat index is updated. This follows the original IL at `009d`–`00b8`, which replaces the candidate only when the new distance is strictly smaller. It does not establish original runtime behavior on a captured tie.

## Loudness and volumes

The LiSA dump section loudness values are `[0, 0.6666667, 1, 0.5, 0.333333343, 0.8333333, 0.166666672]`: ranks `[0, 4, 6, 3, 2, 5, 1] / 6`, consistent with the original rank formula and scale 1. The test checks those captured values and separately exercises the compiled ranking on synthetic distinct RMS levels. Equal RMS values compare equivalent; original `std._Sort` (`06000FAB`, calls at `0215` and `02b8`) and host `std::sort` are not guaranteed to assign tied ranks identically. No original tie oracle is available; duplicate beat indices can also make the final ordering implementation-dependent.

LiSA DAT `/tmp/opencode/redat-scan/DMLLSlzAhN_v18` SHA-256 `2efb9013e11fa25d2be0f38432482c60f684f409ad38cc63faab3a35c2abbda1`: all 468 captured beat volumes agree with its serialized `beatVols` to maximum absolute error `5.0000000007e-7`; all seven section loudness values agree to `3.4300000001e-7`, consistent with six-decimal JSON serialization. Captured beat volumes span 0 to 1. The synthetic constant RMS case checks `(value-min)/(max(max,0.3)-min)`, including the 0.3 floor. The dump and DAT both contain outputs, not the input RMS frames: these checks cannot independently reproduce the captured loudness or beat volumes, establish each interval's RMS, or confirm tie behavior. Empty or zero-denominator cases are not validated against the game.

## Sv7OljraqJ section count

Stock DAT SHA-256 `d13be1ed539990c42796ad4813a9c831c9e7f7258ad84e6271d77cc118ef461c` has 610 beats, phase 3 and 11 sections. Rust output `/tmp/opencode/section-parity/Sv7OljraqJ.dat` SHA-256 `bfedf831333ca379f6357c3eff6977cfc4bd4974425ec17f2d754b553a27d3aa` has 609 beats, phase 3 and 10 sections; both have 152 bars. Stock has consecutive boundaries at 217.327164 (beat 463) and 224.943314 (beat 479), where the Rust output has one at 221.077194 (beat 471). Other starts are close, including 209.827118 and 269.943573. The difference is therefore a different boundary set before or during snapping, not a missing final bar from a different phase. The stock unsnapped boundaries, feature matrices and segmentation retry history for this song are unavailable; neither SBic nor beat-tracker differences can be isolated as the cause from these final files. No numerical parity claim is made for the Rust engine.

## Unresolved

Obtain original pre-snap section boundaries and RMS frames to validate the full captured computation; validate ties with the original MSVC sort and investigate estimator phase independently. No compiler-built byte matching or native assembly evidence is claimed here.
