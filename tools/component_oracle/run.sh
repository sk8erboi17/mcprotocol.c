#!/bin/sh
# Regenerates tests/fixtures/components/26.3.tsv: the wire bytes of every item
# data component of 26.3 inside a real clientbound set_equipment packet.
# Needs Java 25+ and the 26.3 client classpath (never committed):
#   MC_REF_CLASSPATH = the classpath, or a file holding it; default
#   ../mcprotocol-ref/26.3/classpath.txt (next to the main checkout).
set -eu
ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
SRC=${MC_REF_CLASSPATH:-}
if [ -z "$SRC" ]; then
    SRC="$ROOT/../mcprotocol-ref/26.3/classpath.txt"
    if [ ! -f "$SRC" ]; then
        COMMON=$(git -C "$ROOT" rev-parse --path-format=absolute --git-common-dir 2>/dev/null || true)
        SRC="$COMMON/../../mcprotocol-ref/26.3/classpath.txt"
    fi
fi
if [ -f "$SRC" ]; then CP=$(cat "$SRC"); else CP=$SRC; fi
[ -n "$CP" ] || { echo "run.sh: no 26.3 classpath; set MC_REF_CLASSPATH" >&2; exit 2; }
BUILD=$(mktemp -d "${TMPDIR:-/tmp}/mccomp-oracle.XXXXXX")
trap 'rm -rf "$BUILD"' EXIT HUP INT TERM
mkdir "$BUILD/classes" "$BUILD/work"
javac -nowarn -encoding UTF-8 -cp "$CP" -d "$BUILD/classes" \
    "$ROOT/tools/inventory_oracle/OracleEnv.java" \
    "$ROOT/tools/component_oracle/ComponentOracle.java"
mkdir -p "$ROOT/tests/fixtures/components"
(cd "$BUILD/work" && java -Djava.awt.headless=true -cp "$CP:$BUILD/classes" \
    ComponentOracle "$ROOT/tests/fixtures/components/26.3.tsv" \
    "$ROOT/tests/fixtures/components/equipment.tsv")
