#!/bin/sh
# Differential oracle of the session-management wire formats: runs Mojang's
# 26.3 packet codecs (ClientIntentionPacket, cookie responses, custom query,
# transfer, known packs, registry data) on fixed inputs and writes the hex
# fixture the C wire test compares against. Needs Java 25+ and the 26.3
# client classpath (never committed; MC_REF_CLASSPATH or ../mcprotocol-ref).
#
#   tools/session_oracle/run.sh            regenerate the fixture
#   tools/session_oracle/run.sh --check    compare with the committed file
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
FIXTURE="$ROOT/tests/fixtures/session/wire.txt"
BUILD=$(mktemp -d "${TMPDIR:-/tmp}/mc777-session-oracle.XXXXXX")
trap 'rm -rf "$BUILD"' EXIT HUP INT TERM
mkdir "$BUILD/classes"
javac -nowarn -XDsuppressNotes -encoding UTF-8 -cp "$REF_CLASSPATH" -d "$BUILD/classes" "$ROOT/tools/session_oracle/SessionOracle.java"
java -Djava.awt.headless=true -cp "$REF_CLASSPATH:$BUILD/classes" SessionOracle >"$BUILD/wire.txt" \
    || { echo "run.sh: SessionOracle failed" >&2; exit 1; }
if [ "${1:-}" = "--check" ]; then
    diff "$BUILD/wire.txt" "$FIXTURE" >/dev/null || { echo "FAIL $FIXTURE differs from the oracle" >&2; exit 1; }
    echo "session oracle: fixture is up to date"
    exit 0
fi
mkdir -p "$(dirname "$FIXTURE")"
cp "$BUILD/wire.txt" "$FIXTURE"
echo "wrote $(grep -vc '^#' "$FIXTURE") lines in $FIXTURE"
