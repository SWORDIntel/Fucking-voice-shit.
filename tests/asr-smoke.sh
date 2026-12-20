#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT HUP INT TERM
printf '%s\n' 'Would a smaller model be better?' > "$tmp/reference.txt"
printf '%s\n' 'would a smaller model be better' > "$tmp/exact.txt"
printf '%s\n' 'Burada smaller model be better' > "$tmp/hypothesis.txt"
python3 scripts/score_asr.py "$tmp/reference.txt" "$tmp/exact.txt" "$tmp/hypothesis.txt" > "$tmp/out"
grep -F 'exact.txt: WER 0.00%' "$tmp/out"
grep -F 'hypothesis.txt: WER 33.33%' "$tmp/out"
