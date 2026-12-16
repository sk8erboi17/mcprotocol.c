#!/bin/sh
# Extracts the per-block movement data of vanilla 1.8.8 into
# schema/derived/188-block-physics.json and regenerates the GENERATED-47 slot
# of api.c.
#
#   tools/physics188_extractor/run.sh [output.json]
set -eu

here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)
. "$here/../physics188_ref/env.sh"
output=${1:-"$root/schema/derived/188-block-physics.json"}

classes="$here/build/classes"
rm -rf "$classes"
mkdir -p "$classes"
"$JAVAC188" -nowarn -encoding UTF-8 -cp "$CLASSPATH188" -d "$classes" "$here/Extract188.java"
"$JAVA188" -cp "$classes:$CLASSPATH188" Extract188 "$output"
python3 "$here/../physics188_gen.py" --json "$output" --api-source "$root/api.c"
