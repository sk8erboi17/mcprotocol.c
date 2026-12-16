#!/bin/sh
# Extracts what the vanilla 1.8.8 renderer asks of blocks, biomes and items into
# schema/derived/188-render.json and regenerates the GENERATED-188 slot of render.m.
#
#   tools/render188_gen/run.sh [output.json]
set -eu

here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)
. "$root/tools/physics188_ref/env.sh"
output=${1:-"$root/schema/derived/188-render.json"}

classes="$here/build/classes"
rm -rf "$classes"
mkdir -p "$classes"
"$JAVAC188" -nowarn -encoding UTF-8 -cp "$CLASSPATH188" -d "$classes" "$here/Render188.java"
"$JAVA188" -Djava.awt.headless=true -cp "$classes:$CLASSPATH188" Render188 "$output"
python3 "$root/tools/render188_gen.py" --json "$output" --source "$root/render.m"
