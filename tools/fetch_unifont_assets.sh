#!/bin/sh
# Copy the Unifont font data used by HIGH from the official launcher asset store
# on this machine into the git-ignored assets/ tree. Read-only use of the store;
# nothing is downloaded. Usage: tools/fetch_unifont_assets.sh [assets_dir]
# (MC_ASSET_STORE overrides the launcher store location.)
set -eu
DEST=${1:-${HIGH_ASSETS:-assets}}
STORE=${MC_ASSET_STORE:-"$HOME/Library/Application Support/minecraft/assets"}
[ -d "$STORE/indexes" ] || { echo "no launcher asset store at $STORE" >&2; exit 1; }
# newest index (highest number) that lists unifont.zip
IDX=
best=-1
for f in "$STORE"/indexes/*.json; do
  grep -q '"minecraft/font/unifont.zip"' "$f" || continue
  n=$(basename "$f" .json)
  case $n in ''|*[!0-9]*) continue;; esac
  if [ "$n" -gt "$best" ]; then best=$n; IDX=$f; fi
done
[ -n "$IDX" ] || { echo "no asset index lists minecraft/font/unifont.zip" >&2; exit 1; }
echo "using index $IDX"
for name in font/unifont.zip font/unifont_jp.zip font/unifont_pua.zip \
            font/include/unifont.json font/include/unifont_pua.json; do
  h=$(tr ',{}' '\n\n\n' < "$IDX" | grep -A1 "\"minecraft/$name\"" | grep -o '[0-9a-f]\{40\}' | head -1)
  [ -n "$h" ] || { echo "missing $name in index" >&2; exit 1; }
  src="$STORE/objects/$(echo "$h" | cut -c1-2)/$h"
  [ -f "$src" ] || { echo "object $h for $name not in store" >&2; exit 1; }
  mkdir -p "$DEST/minecraft/$(dirname "$name")"
  cp "$src" "$DEST/minecraft/$name"
  echo "  $name <- $h"
done
