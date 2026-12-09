#!/bin/sh
# Regenerates schema/derived/777-items-light.json from the Minecraft 26.3
# client classes, then the GENERATED-777-ITEMS and GENERATED-777-LIGHT slots
# of api.c (tools/inventory_gen.py).
#
# Needs Java 25+ and the 26.3 client classpath (client.jar + libraries),
# which is never committed. MC_REF_CLASSPATH is either the classpath itself
# or, when it names a file, a file holding it; the default is the reference
# checkout next to this repository (or next to the main checkout when this
# is a git worktree):
#   ../mcprotocol-ref/26.3/classpath.txt
#
# Usage: tools/medium_extractor/run.sh [output.json]
#        tools/medium_extractor/run.sh --samples
#            prints the Mojang values tests/medium_itemdata_test.c expects
#            (PrintItemsLightSamples.java) instead of extracting.
#        tools/medium_extractor/run.sh --check
#            compares those values byte for byte with the BEGIN SAMPLES ...
#            END SAMPLES block of tests/medium_itemdata_test.c: prints
#            "identical" and exits 0, or prints a diff and exits 1.
set -eu

SAMPLES=
CHECK=
case ${1:-} in
    --samples)
        SAMPLES=1
        shift
        ;;
    --check)
        SAMPLES=1
        CHECK=1
        shift
        ;;
esac

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
OUTPUT=${1:-"$ROOT/schema/derived/777-items-light.json"}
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

BUILD=$(mktemp -d "${TMPDIR:-/tmp}/mc777-items-light.XXXXXX")
trap 'rm -rf "$BUILD"' EXIT HUP INT TERM

javac -nowarn -encoding UTF-8 -cp "$REF_CLASSPATH" -d "$BUILD" \
    "$ROOT/tools/medium_extractor/ExtractItemsLight.java" \
    "$ROOT/tools/medium_extractor/PrintItemsLightSamples.java"
if [ -n "$SAMPLES" ] && [ -z "$CHECK" ]; then
    # Game log lines go to stderr; stdout is the C fragment.
    (cd "$BUILD" && java -Djava.awt.headless=true -cp "$REF_CLASSPATH:$BUILD" \
        PrintItemsLightSamples)
    exit 0
fi
if [ -n "$CHECK" ]; then
    (cd "$BUILD" && java -Djava.awt.headless=true -cp "$REF_CLASSPATH:$BUILD" \
        PrintItemsLightSamples) >"$BUILD/samples.c"
    awk '/^\/\* ---- BEGIN SAMPLES/{inside = 1} inside {print} /^\/\* ---- END SAMPLES/{inside = 0}' \
        "$ROOT/tests/medium_itemdata_test.c" >"$BUILD/test-samples.c"
    if cmp -s "$BUILD/test-samples.c" "$BUILD/samples.c"; then
        echo identical
        exit 0
    fi
    (cd "$BUILD" && diff -u test-samples.c samples.c) || true
    echo "run.sh: the SAMPLES block of tests/medium_itemdata_test.c differs from --samples" >&2
    exit 1
fi
# The game writes logs and caches relative to the working directory.
(cd "$BUILD" && java -Djava.awt.headless=true -cp "$REF_CLASSPATH:$BUILD" \
    ExtractItemsLight "$OUTPUT.tmp")
mv "$OUTPUT.tmp" "$OUTPUT"

if [ -z "${MC_EXTRACT_ONLY:-}" ]; then
    "$PYTHON" "$ROOT/tools/inventory_gen.py" --json "$OUTPUT" --api-source "$ROOT/api.c"
fi
