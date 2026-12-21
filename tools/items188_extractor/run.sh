#!/bin/sh
# Extracts the items, recipes, enchantments and hand-related block data of
# vanilla 1.8.8 into schema/derived/188-items.json and regenerates the
# GENERATED-47-ITEM slot of api.c.
#
#   tools/items188_extractor/run.sh [output.json]
set -eu

here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)
. "$here/../physics188_ref/env.sh"
output=${1:-"$root/schema/derived/188-items.json"}

classes="$here/build/classes"
rm -rf "$classes"
mkdir -p "$classes"
"$JAVAC188" -nowarn -encoding UTF-8 -cp "$CLASSPATH188" -d "$classes" "$here/ExtractItems188.java"
"$JAVA188" -cp "$classes:$CLASSPATH188" ExtractItems188 "$output"
python3 "$here/../items188_gen.py" --json "$output" --api-source "$root/api.c"
