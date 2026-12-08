#!/bin/sh
# Regenerates the oracle traces of the MEDIUM inventory and light tests
# from Mojang's 26.3 code run headless:
#   tests/fixtures/inventory/oracle/*.trace   (InventoryOracle, mcinv 1)
#   tests/fixtures/light/oracle/*.trace       (LightOracle, mclight 1)
#
# Both oracles run twice, each run in a fresh JVM, and the traces are only
# written when the two runs agree byte for byte (determinism self-check).
#
# Needs Java 25+ and the 26.3 client classpath (client.jar + libraries),
# which is never committed. MC_REF_CLASSPATH is either the classpath itself
# or, when it names a file, a file holding it; the default is the reference
# checkout next to this repository (or next to the main checkout when this
# is a git worktree):
#   ../mcprotocol-ref/26.3/classpath.txt
#
# Usage: tools/inventory_oracle/run.sh [fixtures root]
#   The fixtures root defaults to tests/fixtures; the traces go to
#   <root>/inventory/oracle and <root>/light/oracle, replacing the *.trace
#   files there.
set -eu

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
FIXTURES=${1:-"$ROOT/tests/fixtures"}
case $FIXTURES in
    /*) ;;
    *) FIXTURES="$(pwd)/$FIXTURES" ;;
esac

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

BUILD=$(mktemp -d "${TMPDIR:-/tmp}/mcinv-oracle.XXXXXX")
trap 'rm -rf "$BUILD"' EXIT HUP INT TERM
mkdir "$BUILD/classes"

javac -nowarn -encoding UTF-8 -cp "$REF_CLASSPATH" -d "$BUILD/classes" \
    "$ROOT"/tools/inventory_oracle/*.java

# run_oracle <class> <output dir> <work dir>: the game writes logs and caches
# relative to the working directory, so every run gets a new, empty one. The
# order of identity-hashed maps (registry holders) follows the identity hash
# codes of the main thread, which follow what that thread did before (a
# previous run's logs/ directory changes it), so the runs must start alike.
run_oracle() {
    mkdir -p "$2" "$3"
    if ! (cd "$3" && java -Djava.awt.headless=true \
            -cp "$REF_CLASSPATH:$BUILD/classes" "$1" "$2") \
            >"$3/oracle.log" 2>&1; then
        tail -n 40 "$3/oracle.log" >&2
        echo "run.sh: $1 failed" >&2
        exit 1
    fi
    grep "oracle: [0-9]* traces" "$3/oracle.log" | sed 's/.*\]: *//' || true
}

for pass in 1 2; do
    run_oracle InventoryOracle "$BUILD/run$pass/inventory" "$BUILD/work$pass/inventory"
    run_oracle LightOracle "$BUILD/run$pass/light" "$BUILD/work$pass/light"
done

if ! diff -r "$BUILD/run1" "$BUILD/run2" >/dev/null; then
    diff -rq "$BUILD/run1" "$BUILD/run2" >&2 || true
    echo "run.sh: the two oracle runs differ; nothing written" >&2
    exit 1
fi

for kind in inventory light; do
    dest="$FIXTURES/$kind/oracle"
    mkdir -p "$dest"
    rm -f "$dest"/*.trace
    cp "$BUILD/run1/$kind"/*.trace "$dest/"
    count=$(ls "$dest"/*.trace | wc -l | tr -d ' ')
    echo "run.sh: $count $kind traces in $dest"
done
