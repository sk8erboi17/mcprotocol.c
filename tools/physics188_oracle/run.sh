#!/bin/sh
# 1.8.8 physics oracle: the vanilla client's own EntityPlayerSP, in a real
# WorldClient without a window, plays random worlds, keys and server events and
# prints a trace (the format is in src/PhysicsOracle.java).
#
#   tools/physics188_oracle/run.sh FIRST_SEED COUNT TICKS > trace
#
# tests/medium_188_trace_test replays a trace on api.c, from a file or stdin;
# fuzz.sh runs the two against each other. ORACLE188 names another main class of
# src/: EntityOracle for the entities, riding and beds.
set -eu

here=$(cd "$(dirname "$0")" && pwd)
. "$here/../physics188_ref/env.sh"

classes="$here/build/classes"
if [ ! -f "$classes/.stamp" ] || [ -n "$(find "$here/src" -newer "$classes/.stamp" -name '*.java')" ]; then
    rm -rf "$classes"
    mkdir -p "$classes"
    "$JAVAC188" -nowarn -encoding UTF-8 -cp "$CLASSPATH188" -d "$classes" "$here"/src/*.java >&2
    touch "$classes/.stamp"
fi
cd "$here/build" # the client writes its logs/ here
exec "$JAVA188" -XX:+DisplayVMOutputToStderr -cp "$classes:$CLASSPATH188" "${ORACLE188:-PhysicsOracle}" "$@"
