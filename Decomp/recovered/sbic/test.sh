#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../../.."
tmpdir=$(mktemp -d)
trap 'rm -rf "$tmpdir"' EXIT
${CXX:-g++} -O2 -ffp-contract=off -std=c++17 Decomp/recovered/sbic/test_sbic.cpp -o "$tmpdir/sbic"
root=${1:-/tmp/opencode/redat-sbic-vectors}
"$tmpdir/sbic" "$root/features-8x8080.f32" 8080 > "$tmpdir/result"
cat > "$tmpdir/expected" <<'EXPECTED'
5: 0 265 537 1436 1974 2860 4293 5269 5628 6493 7396 8079
10: 0 538 1797 6354 8079
7.5: 0 538 1797 4313 5272 5631 6496 7308 8079
EXPECTED
diff -u "$tmpdir/expected" "$tmpdir/result"
cat "$tmpdir/result"
"$tmpdir/sbic" "$root/samples/1D6oCx3OyU/features.f32" 8861 5 10 > "$tmpdir/result"
cat > "$tmpdir/expected" <<'EXPECTED'
5: 0 718 1377 1976 2486 2814 3473 4072 4849 5688 6646 7185 7664 8383 8860
10: 0 719 1378 4615 4915 5694 7193 8392 8860
EXPECTED
diff -u "$tmpdir/expected" "$tmpdir/result"
"$tmpdir/sbic" "$root/samples/SaCoRLuRZ7/features.f32" 1947 5 10 20 > "$tmpdir/result"
cat > "$tmpdir/expected" <<'EXPECTED'
5: 0 493 1091 1565 1946
10: 0 493 1091 1565 1946
20: 0 659 1078 1555 1946
EXPECTED
diff -u "$tmpdir/expected" "$tmpdir/result"
echo 'All eight captured SBic calls match.'
