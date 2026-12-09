#!/bin/sh
# Generates the expected values of tests/medium_light_test.c that come from
# Mojang code: its GENERATED light region (LightUnitOracle.java), i.e. the
# light properties and face occlusion of the block states the scenarios use,
# the light scenarios run through Mojang's 26.3 LevelLightEngine as the
# client drives it (with the chunk and light packet bytes a server-side
# engine produced), and LongOpenHashSet(512, 0.5F) iteration orders of
# fastutil 8.5.18.
#
# Needs Java 25+ and the 26.3 client classpath (client.jar + libraries),
# which is never committed. MC_REF_CLASSPATH is either the classpath itself
# or, when it names a file, a file holding it; the default is the reference
# checkout next to this repository (or next to the main checkout when this
# is a git worktree):
#   ../mcprotocol-ref/26.3/classpath.txt
# A run takes about 10 seconds.
#
# Usage: tools/unit_oracle/light/run.sh [--check | --write]
#   (no option)  prints the region, marker lines included, to stdout
#   --check      compares it byte for byte with the region in the test:
#                prints "identical" and exits 0, or prints a diff and exits 1
#   --write      replaces the region in the test
set -eu

MODE=print
case ${1:-} in
    "") ;;
    --check) MODE=check ;;
    --write) MODE=write ;;
    *)
        echo "usage: $0 [--check | --write]" >&2
        exit 2
        ;;
esac

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../../.." && pwd)
TEST="$ROOT/tests/medium_light_test.c"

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

BUILD=$(mktemp -d "${TMPDIR:-/tmp}/mclight-unit.XXXXXX")
trap 'rm -rf "$BUILD"' EXIT HUP INT TERM
mkdir "$BUILD/classes" "$BUILD/work"

javac -nowarn -encoding UTF-8 -cp "$REF_CLASSPATH" -d "$BUILD/classes" \
    "$ROOT/tools/unit_oracle/light/LightUnitOracle.java"

# The game writes logs and caches relative to the working directory: the
# oracle runs in a new, empty one.
if ! (cd "$BUILD/work" && java -Djava.awt.headless=true \
        -cp "$REF_CLASSPATH:$BUILD/classes" LightUnitOracle "$BUILD/generated.c") \
        >"$BUILD/oracle.log" 2>&1; then
    tail -n 40 "$BUILD/oracle.log" >&2
    echo "run.sh: LightUnitOracle failed" >&2
    exit 1
fi

case $MODE in
print)
    cat "$BUILD/generated.c"
    ;;
check)
    # every GENERATED region of the test, marker lines included, in file order
    awk '/^\/\* ---- BEGIN GENERATED /{inside = 1} inside {print} /^\/\* ---- END GENERATED /{inside = 0}' \
        "$TEST" >"$BUILD/test-regions.c"
    if cmp -s "$BUILD/test-regions.c" "$BUILD/generated.c"; then
        echo identical
        exit 0
    fi
    (cd "$BUILD" && diff -u test-regions.c generated.c) || true
    echo "run.sh: the GENERATED regions of $TEST differ from the regenerated ones" >&2
    exit 1
    ;;
write)
    # Each region of the test is replaced by the generated region of the
    # same name. Nothing is written unless the test holds the generated
    # regions, in the same order.
    if ! awk -v generated="$BUILD/generated.c" -v output="$BUILD/test.c" '
        function region_name(text, fields) {
            split(text, fields, " ")
            sub(/:$/, "", fields[5])
            return fields[5]
        }
        BEGIN {
            count = 0
            name = ""
            while ((getline text < generated) > 0) {
                if (text ~ /^\/\* ---- BEGIN GENERATED /) {
                    name = region_name(text)
                    order[++count] = name
                    size[name] = 0
                }
                if (name != "") lines[name, ++size[name]] = text
                if (text ~ /^\/\* ---- END GENERATED /) name = ""
            }
            close(generated)
            found = 0
            skipping = 0
            bad = 0
        }
        /^\/\* ---- BEGIN GENERATED / {
            name = region_name($0)
            if (skipping || ++found > count || order[found] != name) bad = 1
            for (i = 1; i <= size[name]; i++) print lines[name, i] > output
            skipping = 1
            next
        }
        skipping && /^\/\* ---- END GENERATED / { skipping = 0; next }
        skipping { next }
        { print > output }
        END { if (bad || skipping || found != count) exit 1 }' "$TEST"; then
        echo "run.sh: $TEST does not hold the generated regions; nothing written" >&2
        exit 1
    fi
    cat "$BUILD/test.c" >"$TEST"
    echo "run.sh: GENERATED regions of $TEST replaced"
    ;;
esac
