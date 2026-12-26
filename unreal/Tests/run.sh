#!/bin/sh
# Builds the plain C++ rules with g++ and checks them against the JavaScript code. No Unreal needed.
# Run from anywhere: sh unreal/Tests/run.sh
set -e
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
OUT=$(mktemp -d)
node "$ROOT/tools/unreal-fixtures.mjs" "$OUT"
# every plain C++ file lives in a folder called Rules (Core/Rules, Player/Rules, ...)
INCLUDES=""
SOURCES=""
for D in "$ROOT"/unreal/Source/Z1/*/Rules; do
  INCLUDES="$INCLUDES -I$D"
  for F in "$D"/*.cpp; do [ -f "$F" ] && SOURCES="$SOURCES $F"; done
done
# -Wshadow because Unreal treats shadowed names as errors. Add new rule tests as extra *_test.cpp files.
for T in "$ROOT"/unreal/Tests/*_test.cpp; do
  BIN="$OUT/$(basename "$T" .cpp)"
  g++ -std=c++20 -O2 -Wall -Wextra -Wshadow -Wno-unused-parameter -Werror $INCLUDES -I"$ROOT/unreal/Source/Z1" "$T" $SOURCES -o "$BIN"
  "$BIN" "$OUT"
done
