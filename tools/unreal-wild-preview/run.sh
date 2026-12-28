#!/bin/sh
# Draws the wild animals, birds and scenes without Unreal (needs g++).
# usage: sh tools/unreal-wild-preview/run.sh <out.ppm> <width> <height> beasts|one|gaits|moods|birds|flock|scene [number]
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
RULES="$HERE/../../unreal/Source/Z1/Wildlife/Rules"
OUT=${Z1_PREVIEW_DIR:-/tmp/z1-wild-preview}
mkdir -p "$OUT"
g++ -std=c++20 -O2 -I"$RULES" "$HERE/preview.cpp" "$RULES"/Z1Wild*.cpp -o "$OUT/preview"
"$OUT/preview" "$@"
