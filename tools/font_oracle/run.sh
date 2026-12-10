#!/bin/sh
# Oracle of the HIGH unihex font provider (tests/fixtures/font/unihex.txt): runs Mojang's
# 26.3 UnihexProvider on the real unifont.zip. Needs Java 25+, the 26.3 client classpath
# (never committed; MC_REF_CLASSPATH or ../mcprotocol-ref) and the Unifont assets
# (make high-fonts) in HIGH_ASSETS (default ./assets).
#
#   tools/font_oracle/run.sh            regenerate the fixture
#   tools/font_oracle/run.sh --check    compare with the committed file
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
if [ -f "$CLASSPATH_SOURCE" ]; then REF_CLASSPATH=$(cat "$CLASSPATH_SOURCE"); else REF_CLASSPATH=$CLASSPATH_SOURCE; fi
ASSETS=${HIGH_ASSETS:-$ROOT/assets}
FIXTURE="$ROOT/tests/fixtures/font/unihex.txt"
BUILD=$(mktemp -d "${TMPDIR:-/tmp}/mc777-font-oracle.XXXXXX")
trap 'rm -rf "$BUILD"' EXIT HUP INT TERM
mkdir "$BUILD/classes"
javac -nowarn -XDsuppressNotes -encoding UTF-8 -cp "$REF_CLASSPATH" -d "$BUILD/classes" "$ROOT/tools/font_oracle/FontOracle.java"
java -Xss4m -Djava.awt.headless=true -cp "$REF_CLASSPATH:$BUILD/classes" FontOracle \
    "$ASSETS/minecraft/font/include/unifont.json" "$ASSETS/minecraft/font/unifont.zip" "$BUILD/unihex.txt" >"$BUILD/log" 2>&1 \
    || { tail -n 40 "$BUILD/log" >&2; echo "run.sh: FontOracle failed" >&2; exit 1; }
if [ "${1:-}" = "--check" ]; then
    diff "$BUILD/unihex.txt" "$FIXTURE" >/dev/null || { echo "FAIL $FIXTURE differs from the oracle" >&2; exit 1; }
    echo "font oracle: fixture is up to date"
    exit 0
fi
mkdir -p "$(dirname "$FIXTURE")"
cp "$BUILD/unihex.txt" "$FIXTURE"
echo "wrote $(grep -vc '^#' "$FIXTURE") lines in $FIXTURE"
