#!/bin/sh
# Oracle of the HIGH particle system (tests/fixtures/particle/particle.txt): runs Mojang's 26.3 particle
# classes (net.minecraft.client.particle) in a stand-in engine from fixed seeds. Needs Java 25+ and the
# 26.3 client classpath (never committed), found like the other oracles (MC_REF_CLASSPATH or ../mcprotocol-ref).
#
#   tools/particle_oracle/run.sh            regenerate the fixture
#   tools/particle_oracle/run.sh --check    compare with the committed file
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
FIXTURE="$ROOT/tests/fixtures/particle/particle.txt"
BUILD=$(mktemp -d "${TMPDIR:-/tmp}/mc777-particle-oracle.XXXXXX")
trap 'rm -rf "$BUILD"' EXIT HUP INT TERM
mkdir "$BUILD/classes" "$BUILD/work"
javac -nowarn -XDsuppressNotes -encoding UTF-8 -cp "$REF_CLASSPATH" -d "$BUILD/classes" "$ROOT"/tools/particle_oracle/ParticleOracle.java
(cd "$BUILD/work" && java -Xss4m -Djava.awt.headless=true -cp "$REF_CLASSPATH:$BUILD/classes" ParticleOracle "$BUILD/particle.txt") >"$BUILD/log" 2>&1 || { tail -n 40 "$BUILD/log" >&2; echo "run.sh: ParticleOracle failed" >&2; exit 1; }
if [ "${1:-}" = "--check" ]; then
    diff "$BUILD/particle.txt" "$FIXTURE" >/dev/null || { echo "FAIL $FIXTURE differs from the oracle" >&2; exit 1; }
    echo "particle oracle: fixture is up to date"
    exit 0
fi
mkdir -p "$(dirname "$FIXTURE")"
cp "$BUILD/particle.txt" "$FIXTURE"
echo "wrote $(grep -vc '^#' "$FIXTURE") lines in $FIXTURE"
