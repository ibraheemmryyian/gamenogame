#!/bin/sh
# Draws downtown without Unreal (needs node, python3 and clang++).
# usage: sh tools/unreal-preview/run.sh <out.ppm> <width> <height> <samples> eyeX eyeY eyeZ lookX lookY lookZ [fov] [hour] [reach] [lod]
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$HERE/../.." && pwd)
OUT=${Z1_PREVIEW_DIR:-/tmp/z1-preview}
mkdir -p "$OUT"
[ -f "$OUT/nav.bin" ] || node "$ROOT/tools/unreal-fixtures-city.mjs" "$OUT"
python3 "$HERE/shaders.py" "$OUT/shaders.inc"
clang++ -std=c++20 -O3 -march=native -ffast-math -w -I"$OUT" -I"$HERE" -I"$ROOT/unreal/Source/Z1/Core/Rules" -I"$ROOT/unreal/Source/Z1/City/Rules" \
  "$HERE/preview.cpp" "$ROOT"/unreal/Source/Z1/City/Rules/*.cpp "$ROOT/unreal/Source/Z1/Core/Rules/Z1World.cpp" "$ROOT/unreal/Source/Z1/Core/Rules/Z1Models.cpp" -lpthread -o "$OUT/preview"
"$OUT/preview" "$OUT" "$@"
