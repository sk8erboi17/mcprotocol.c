#!/bin/sh
# O1 oracle of the HIGH player model: regenerates tests/fixtures/model/model.trace
# by running Mojang's 26.3 PlayerModel / HumanoidModel / LivingEntity code
# (setupAnim, walk animation, body and head yaw, swing, third-person camera clip,
# default skin choice). Only numbers are written.
#
#   tools/model_oracle/run.sh            regenerate the fixture
#   tools/model_oracle/run.sh --check    regenerate twice and compare with the committed file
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
FIXTURE="$ROOT/tests/fixtures/model/model.trace"
BUILD=$(mktemp -d "${TMPDIR:-/tmp}/mc777-model-oracle.XXXXXX")
trap 'rm -rf "$BUILD"' EXIT HUP INT TERM

javac -nowarn -XDsuppressNotes -encoding UTF-8 -cp "$REF_CLASSPATH" -d "$BUILD" \
    "$ROOT/tools/model_oracle/ModelOracle.java" \
    "$ROOT/tools/physics_oracle/src/OracleLevel.java" \
    "$ROOT/tools/physics_oracle/src/OraclePlayer.java" \
    "$ROOT/tools/physics_oracle/src/Scenario.java"

run() {
    (cd "$BUILD" && java -Xss4m -Djava.awt.headless=true -cp "$REF_CLASSPATH:$BUILD" \
        ModelOracle "$1") >/dev/null
}

if [ "${1:-}" = "--check" ]; then
    run "$BUILD/one.trace"
    run "$BUILD/two.trace"
    cmp -s "$BUILD/one.trace" "$BUILD/two.trace" || { echo "FAIL oracle is not deterministic" >&2; exit 1; }
    cmp -s "$BUILD/one.trace" "$FIXTURE" || { echo "FAIL $FIXTURE differs from the oracle" >&2; exit 1; }
    echo "model oracle: fixture is up to date"
    exit 0
fi
mkdir -p "$(dirname "$FIXTURE")"
run "$BUILD/model.trace"
cp "$BUILD/model.trace" "$FIXTURE"
echo "wrote $FIXTURE"
