#!/bin/sh
# O1 oracle of the MEDIUM block placement and use on a block: regenerates
# tests/fixtures/world/place.trace by running Mojang's 26.3 code
# (MultiPlayerGameMode.performUseItemOn, BlockItem.place, getStateForPlacement) over a matrix of
# block items, faces, hit locations, rotations and surroundings, and
# tests/fixtures/world/break.trace (MultiPlayerGameMode.destroyBlock with the neighbours that
# change) beside it.
#
#   tools/place_oracle/run.sh            regenerate the fixtures
#   tools/place_oracle/run.sh --check    regenerate twice and compare with the committed files
#
# Needs Java 25+ and the 26.3 client classpath (never committed): either the
# classpath in MC_REF_CLASSPATH (or a file holding it) or the reference
# checkout ../mcprotocol-ref/26.3/classpath.txt next to the repository (or
# next to the main checkout when this is a git worktree).
set -eu

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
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
FIXTURE="$ROOT/tests/fixtures/world/place.trace"
BREAK_FIXTURE="$ROOT/tests/fixtures/world/break.trace"
BUILD=$(mktemp -d "${TMPDIR:-/tmp}/mc777-place-oracle.XXXXXX")
trap 'rm -rf "$BUILD"' EXIT HUP INT TERM

javac -nowarn -XDsuppressNotes -encoding UTF-8 -cp "$REF_CLASSPATH" -d "$BUILD" \
    "$ROOT/tools/place_oracle/PlaceOracle.java" \
    "$ROOT/tools/physics_oracle/src/OracleLevel.java" \
    "$ROOT/tools/physics_oracle/src/OraclePlayer.java" \
    "$ROOT/tools/physics_oracle/src/Scenario.java"

run() {
    (cd "$BUILD" && java -Xss4m -Djava.awt.headless=true -cp "$REF_CLASSPATH:$BUILD" \
        PlaceOracle "$1") >/dev/null
}

if [ "${1:-}" = "--check" ]; then
    mkdir "$BUILD/one" "$BUILD/two"
    run "$BUILD/one/place.trace"
    run "$BUILD/two/place.trace"
    cmp -s "$BUILD/one/place.trace" "$BUILD/two/place.trace" && cmp -s "$BUILD/one/break.trace" "$BUILD/two/break.trace" \
        || { echo "FAIL oracle is not deterministic" >&2; exit 1; }
    cmp -s "$BUILD/one/place.trace" "$FIXTURE" || { echo "FAIL $FIXTURE differs from the oracle" >&2; exit 1; }
    cmp -s "$BUILD/one/break.trace" "$BREAK_FIXTURE" || { echo "FAIL $BREAK_FIXTURE differs from the oracle" >&2; exit 1; }
    echo "place oracle: fixtures are up to date"
    exit 0
fi
mkdir -p "$(dirname "$FIXTURE")" "$BUILD/out"
run "$BUILD/out/place.trace"
cp "$BUILD/out/place.trace" "$FIXTURE"
cp "$BUILD/out/break.trace" "$BREAK_FIXTURE"
echo "wrote $FIXTURE"
echo "wrote $BREAK_FIXTURE"
