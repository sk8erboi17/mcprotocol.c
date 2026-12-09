#!/bin/sh
# Regenerates schema/derived/777-place.json from the Minecraft 26.3 client
# classes, then the GENERATED-777-PLACE slot of api.c (tools/place_gen.py).
#
# Needs Java 25+ and the 26.3 client classpath (client.jar + libraries),
# which is never committed. MC_REF_CLASSPATH is either the classpath itself
# or, when it names a file, a file holding it; the default is the reference
# checkout next to this repository (or next to the main checkout when this
# is a git worktree):
#   ../mcprotocol-ref/26.3/classpath.txt
#
# The extractor measures Mojang's own BlockState.useItemOn/useWithoutItem and
# Level.setBlock on the client-side Level of tools/physics_oracle
# (OracleLevel, OraclePlayer); those sources are compiled together with it.
#
# Usage: tools/place_extractor/run.sh [output.json]
set -eu

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
OUTPUT=${1:-"$ROOT/schema/derived/777-place.json"}
case $OUTPUT in
    /*) ;;
    *) OUTPUT="$(pwd)/$OUTPUT" ;;
esac
PYTHON=${PYTHON:-python3}

if [ -n "${MC_REF_CLASSPATH:-}" ]; then
    CLASSPATH_SOURCE=$MC_REF_CLASSPATH
else
    CLASSPATH_SOURCE="$ROOT/../mcprotocol-ref/26.3/classpath.txt"
    if [ ! -f "$CLASSPATH_SOURCE" ]; then
        COMMON=$(git -C "$ROOT" rev-parse --path-format=absolute --git-common-dir 2>/dev/null || true)
        if [ -n "$COMMON" ] && [ -f "$COMMON/../../mcprotocol-ref/26.3/classpath.txt" ]; then
            CLASSPATH_SOURCE="$COMMON/../../mcprotocol-ref/26.3/classpath.txt"
        else
            echo "run.sh: no 26.3 classpath file found; set MC_REF_CLASSPATH" >&2
            exit 2
        fi
    fi
fi

if [ -f "$CLASSPATH_SOURCE" ]; then
    REF_CLASSPATH=$(cat "$CLASSPATH_SOURCE")
else
    REF_CLASSPATH=$CLASSPATH_SOURCE
fi
if [ -z "$REF_CLASSPATH" ]; then
    echo "run.sh: empty 26.3 classpath (set MC_REF_CLASSPATH)" >&2
    exit 2
fi

BUILD=$(mktemp -d "${TMPDIR:-/tmp}/mc777-place.XXXXXX")
trap 'rm -rf "$BUILD"' EXIT HUP INT TERM

javac -nowarn -XDsuppressNotes -encoding UTF-8 -cp "$REF_CLASSPATH" -d "$BUILD" \
    "$ROOT/tools/place_extractor/ExtractPlace.java" \
    "$ROOT/tools/physics_oracle/src/OracleLevel.java" \
    "$ROOT/tools/physics_oracle/src/OraclePlayer.java" \
    "$ROOT/tools/physics_oracle/src/Scenario.java"
# The game writes logs and caches relative to the working directory.
(cd "$BUILD" && java -Xss4m -Djava.awt.headless=true -cp "$REF_CLASSPATH:$BUILD" \
    ExtractPlace "$OUTPUT.tmp")
mv "$OUTPUT.tmp" "$OUTPUT"

if [ -z "${MC_EXTRACT_ONLY:-}" ]; then
    "$PYTHON" "$ROOT/tools/place_gen.py" --json "$OUTPUT" --api-source "$ROOT/api.c"
fi
