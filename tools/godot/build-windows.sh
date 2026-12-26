#!/usr/bin/env bash
# Builds the Windows version of the z1 Godot client: build/z1-windows-<commit>.zip, a folder with z1.exe to double-click.
# Uses only Godot's official free downloads (editor and export templates), checked against Godot's published SHA-512 sums.
# Runs on Linux (and in GitHub Actions). Usage:  tools/godot/build-windows.sh [--smoke | --editor-only]
#   --smoke  also exports a Linux build and runs a short headless benchmark with it, to prove the exported game
#            starts, has its map data and can write results (Windows builds can't run here).
#   --editor-only  only download and check the Godot editor, then stop (for running the tests).
# Environment: GODOT_VERSION (default 4.8), GODOT_CACHE (default ~/.cache/z1-godot), GODOT_BIN (use this editor instead).
set -euo pipefail

say() { printf '\n== %s\n' "$*"; }
fail() { printf 'build-windows: %s\n' "$*" >&2; exit 1; }

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
VERSION="${GODOT_VERSION:-4.8}"
TAG="${VERSION}-stable"
CACHE="${GODOT_CACHE:-$HOME/.cache/z1-godot}/$TAG"
BASE="https://github.com/godotengine/godot-builds/releases/download/$TAG"
SMOKE=0; EDITOR_ONLY=0
case "${1:-}" in
  --smoke) SMOKE=1 ;;
  --editor-only) EDITOR_ONLY=1 ;;
  "") ;;
  *) fail "unknown option ${1}; use --smoke or --editor-only" ;;
esac

mkdir -p "$CACHE"
fetch() {   # fetch <file>: download once into the cache and check it against SHA512-SUMS.txt
  local f="$1"
  [[ -f "$CACHE/SHA512-SUMS.txt" ]] || curl -fsSL --retry 3 -o "$CACHE/SHA512-SUMS.txt" "$BASE/SHA512-SUMS.txt" || fail "could not download Godot's checksums from $BASE"
  if [[ ! -f "$CACHE/$f" ]]; then
    say "Downloading $f"
    curl -fL --retry 3 -o "$CACHE/$f.part" "$BASE/$f" || fail "could not download $BASE/$f"
    mv "$CACHE/$f.part" "$CACHE/$f"
  fi
  local want; want="$(awk -v f="$f" '$2 == f {print $1}' "$CACHE/SHA512-SUMS.txt")"
  [[ -n "$want" ]] || fail "$f is not in Godot's SHA512-SUMS.txt for $TAG"
  local got; got="$(sha512sum "$CACHE/$f" | cut -d' ' -f1)"
  if [[ "$got" != "$want" ]]; then rm -f "$CACHE/$f"; fail "$f does not match Godot's published checksum; deleted it, run again to re-download"; fi
}

# 1. Godot editor (headless capable) and the export templates we need
if [[ -n "${GODOT_BIN:-}" ]]; then GODOT="$GODOT_BIN"
else
  EDITOR_ZIP="Godot_v${TAG}_linux.x86_64.zip"
  fetch "$EDITOR_ZIP"
  GODOT="$CACHE/Godot_v${TAG}_linux.x86_64"
  [[ -x "$GODOT" ]] || { unzip -q -o "$CACHE/$EDITOR_ZIP" -d "$CACHE"; chmod +x "$GODOT"; }
fi
if [[ $EDITOR_ONLY == 1 ]]; then "$GODOT" --version; exit 0; fi
TPL_DIR="$HOME/.local/share/godot/export_templates/${VERSION}.stable"
NEED=(windows_release_x86_64.exe windows_release_x86_64_console.exe)
[[ $SMOKE == 1 ]] && NEED+=(linux_release.x86_64)
missing=0; for t in "${NEED[@]}" version.txt; do [[ -f "$TPL_DIR/$t" ]] || missing=1; done
if [[ $missing == 1 ]]; then
  TPZ="Godot_v${TAG}_export_templates.tpz"
  fetch "$TPZ"
  mkdir -p "$TPL_DIR"
  unzip -q -o -j "$CACHE/$TPZ" templates/version.txt $(printf 'templates/%s ' "${NEED[@]}") -d "$TPL_DIR"
fi
"$GODOT" --version

# 2. A staging copy of the project. The map data sits in a folder Godot is told to ignore (godot/data/.gdignore),
#    which also keeps it out of exports, so the copy drops that marker and keeps surface.png as a plain file.
COMMIT="$(git -C "$ROOT" rev-parse --short=10 HEAD 2>/dev/null || echo unknown)"
BRANCH="$(git -C "$ROOT" rev-parse --abbrev-ref HEAD 2>/dev/null || echo unknown)"
STAGE="$ROOT/build/stage"
OUT="$ROOT/build/windows/z1"
rm -rf "$STAGE" "$OUT"; mkdir -p "$STAGE" "$OUT"
cp -a "$ROOT/godot" "$STAGE/godot"
rm -f "$STAGE/godot/data/.gdignore" "$STAGE/godot/world/assets/terrain/.gdignore"
for f in "$STAGE"/godot/data/world/*.png "$STAGE"/godot/world/assets/terrain/*.png; do printf '[remap]\n\nimporter="keep"\n' > "$f.import"; done
printf '{"commit": "%s", "branch": "%s", "built": "%s", "godot": "%s"}\n' "$COMMIT" "$BRANCH" "$(date -u +%Y-%m-%dT%H:%M:%SZ)" "$TAG" > "$STAGE/godot/platform/build.json"

say "Importing"
"$GODOT" --headless --path "$STAGE/godot" --import >/dev/null 2>&1 || true   # the first import can report errors for files it imports later; the export below is the real check

# 3. Export
say "Exporting Windows build ($COMMIT)"
"$GODOT" --headless --path "$STAGE/godot" --export-release "Windows" "$OUT/z1.exe" 2>&1 | grep -v '^\[' || true
[[ -s "$OUT/z1.exe" ]] || fail "the export made no z1.exe; see the Godot output above"
cp "$ROOT/godot/platform/windows/README.txt" "$ROOT/godot/platform/windows/z1.cfg" "$ROOT/godot/platform/windows/Run benchmark.bat" "$OUT/"
sed -i 's/$/\r/' "$OUT/README.txt" "$OUT/z1.cfg" "$OUT/Run benchmark.bat"   # Windows line endings for Notepad and cmd

ZIP="$ROOT/build/z1-windows-$COMMIT.zip"
rm -f "$ZIP"
(cd "$ROOT/build/windows" && zip -q -r -9 "$ZIP" z1)
say "Built $ZIP ($(du -h "$ZIP" | cut -f1))"

# 4. Optional smoke test of the exported game, on Linux, with no screen
if [[ $SMOKE == 1 ]]; then
  say "Smoke test: exported game, headless, short benchmark"
  LOUT="$ROOT/build/linux"; rm -rf "$LOUT"; mkdir -p "$LOUT"
  "$GODOT" --headless --path "$STAGE/godot" --export-release "Linux smoke test" "$LOUT/z1.x86_64" 2>&1 | grep -v '^\[' || true
  RES="$ROOT/build/smoke"; rm -rf "$RES"; mkdir -p "$RES"
  timeout 300 "$LOUT/z1.x86_64" --headless -- offline fly bench bench-quick "bench-out=$RES" 2>&1 | tail -30
  ls "$RES"/z1-benchmark-*.txt >/dev/null 2>&1 || fail "smoke test: the exported game wrote no benchmark results"
  grep -q "Average" "$RES"/z1-benchmark-*.txt || fail "smoke test: the benchmark results are empty"
  say "Smoke test passed: $(ls "$RES")"
fi
echo "$ZIP"
