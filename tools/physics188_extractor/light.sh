#!/bin/sh
# Extracts the light data, the block entities and the biomes of vanilla 1.8.8
# into schema/derived/188-light.json and regenerates the GENERATED-47-LIGHT slot
# of api.c.
#
#   tools/physics188_extractor/light.sh [output.json]
set -eu

here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)
. "$here/../physics188_ref/env.sh"
output=${1:-"$root/schema/derived/188-light.json"}

classes="$here/build/light-classes"
rm -rf "$classes"
mkdir -p "$classes"
"$JAVAC188" -nowarn -encoding UTF-8 -cp "$CLASSPATH188" -d "$classes" "$here/LightExtract188.java"
"$JAVA188" -cp "$classes:$CLASSPATH188" LightExtract188 "$output"
python3 "$here/../light188_gen.py" --json "$output" --api-source "$root/api.c"
