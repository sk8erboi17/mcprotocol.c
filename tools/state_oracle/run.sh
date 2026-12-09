#!/bin/sh
# O1 oracle of the MEDIUM state layer (chat, tab list, scoreboard, boss bars,
# advancements, recipes, stats, maps, commands, links, resource packs):
# regenerates tests/fixtures/state/*.trace by running Mojang's 26.3 code.
#
#   tools/state_oracle/run.sh            regenerate the fixtures
#   tools/state_oracle/run.sh --check    regenerate twice and compare with the committed files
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
FIXTURES="$ROOT/tests/fixtures/state"
BUILD=$(mktemp -d "${TMPDIR:-/tmp}/mc777-state-oracle.XXXXXX")
trap 'rm -rf "$BUILD"' EXIT HUP INT TERM
mkdir "$BUILD/classes"

# OracleEnv (registries, packet codecs) is shared with the inventory oracle
javac -nowarn -XDsuppressNotes -encoding UTF-8 -cp "$REF_CLASSPATH" -d "$BUILD/classes" \
    "$ROOT"/tools/state_oracle/*.java "$ROOT/tools/inventory_oracle/OracleEnv.java"

# every run starts in a fresh working directory (the game writes logs there)
# and a fresh JVM: identity hash orders must repeat from run to run
run() {
    mkdir -p "$1" "$1.work"
    if ! (cd "$1.work" && java -Xss4m -Djava.awt.headless=true -cp "$REF_CLASSPATH:$BUILD/classes" StateOracle "$1") >"$1.log" 2>&1; then
        tail -n 40 "$1.log" >&2
        echo "run.sh: StateOracle failed" >&2
        exit 1
    fi
}

run "$BUILD/one"
run "$BUILD/two"
if ! diff -r "$BUILD/one" "$BUILD/two" >/dev/null; then
    diff -rq "$BUILD/one" "$BUILD/two" >&2 || true
    echo "FAIL state oracle is not deterministic" >&2
    exit 1
fi

if [ "${1:-}" = "--check" ]; then
    if ! diff -r "$BUILD/one" "$FIXTURES" >/dev/null; then
        diff -rq "$BUILD/one" "$FIXTURES" >&2 || true
        echo "FAIL $FIXTURES differs from the oracle" >&2
        exit 1
    fi
    echo "state oracle: fixtures are up to date"
    exit 0
fi
mkdir -p "$FIXTURES"
rm -f "$FIXTURES"/*.trace
cp "$BUILD/one"/*.trace "$FIXTURES/"
grep '^id ' "$BUILD/one.log" | sort > "$BUILD/ids.txt" || true
echo "wrote $(ls "$FIXTURES"/*.trace | wc -l | tr -d ' ') traces in $FIXTURES"
if [ -n "${STATE_ORACLE_IDS:-}" ]; then cp "$BUILD/ids.txt" "$STATE_ORACLE_IDS"; fi
