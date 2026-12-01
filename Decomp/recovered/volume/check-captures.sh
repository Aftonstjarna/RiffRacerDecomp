#!/usr/bin/env bash
set -euo pipefail
# Supply the parent music directory, e.g. /var/home/afton/Music/Aftonstjarna.
root=${1:?usage: check-captures.sh MUSIC_ROOT}
repo=$(cd "$(dirname "$0")/../../.." && pwd)
bin=$(mktemp "${TMPDIR:-/tmp}/volume-check.XXXXXX")
trap 'rm -f "$bin"' EXIT
g++ -std=c++17 -O2 -Wall -Wextra "$repo/Decomp/recovered/volume/check.cpp" -o "$bin"
run() {
  local path=$1 start=$2 end=$3 duration=$4
  printf '%s: ' "$path"
  ffmpeg -v error -i "$root/$path" -af 'pan=mono|c0=c0' -ar 44100 -f f32le - | "$bin" "$start" "$end" "$duration"
}
run 'LiSA/REALiZE/LiSA - REALiZE.flac' 0.23219947516918182 187.5162811279297 190.481674
run 'Cult of Luna/Vertikal/Cult of Luna - 07 - Disharmonia.flac' 0.03482993319630623 45.1044921875 45.16
run "Kansas/Leftoverture (Expanded Edition)/Kansas - What's on My Mind.flac" 0.08707482367753983 205.6418914794922 208.666687
