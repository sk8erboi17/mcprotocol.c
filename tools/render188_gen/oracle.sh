#!/bin/sh
# Compares the 1.8.8 part of render.m with the renderer of the vanilla client.
#
#   tools/render188_gen/oracle.sh [SEED [SECTIONS [CASES]]]
#
# Oracle188 bakes every block state and draws random sections with BlockRendererDispatcher.
# FrameOracle188 draws random entities, objects, block entities and held items through a recording
# GL11 (gl/), CASES of each. Build tests/high_188_oracle_test and tests/high_188_frame_test first
# (make render188-oracle-check does). ASSETS188 and JAR188 default to assets188/assets and the
# client.jar of the reference.
set -eu

here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)
cd "$root"
. tools/physics188_ref/env.sh
assets=${ASSETS188:-$root/assets188/assets}
jar=${JAR188:-$REF188/client.jar}
[ -d "$assets/minecraft" ] || { echo "oracle.sh: no 1.8.8 assets in $assets (set ASSETS188)" >&2; exit 1; }

build="$here/build"
lwjgl=$(printf '%s\n' "$CLASSPATH188" | tr : '\n' | grep '/lwjgl-2' | head -1)
rm -rf "$build/oracle" "$build/gl"
mkdir -p "$build/oracle" "$build/gl"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

# The lwjgl jar is sealed: its replacements are compiled alone and go before it on the boot class path.
"$JAVAC188" -nowarn -d "$build/gl" "$here"/gl/org/lwjgl/*.java "$here"/gl/org/lwjgl/opengl/*.java
"$JAVAC188" -nowarn -XDignore.symbol.file -encoding UTF-8 -cp "$build/gl:$CLASSPATH188" -d "$build/oracle" \
    tools/physics188_oracle/src/Client188.java tools/physics188_oracle/src/Input188.java "$here/Oracle188.java" "$here/FrameOracle188.java" 2> "$work/err" \
    || { cat "$work/err" >&2; exit 1; }

"$JAVA188" -Djava.awt.headless=true -Xmx3g -cp "$build/oracle:$CLASSPATH188" \
    Oracle188 "$assets" "$work/blocks.bin" "${1:-7}" "${2:-440}" > "$work/log" 2>&1 || { cat "$work/log" >&2; exit 1; }
./tests/high_188_oracle_test "$assets" "$work/blocks.bin"
"$JAVA188" "-Xbootclasspath/a:$build/gl:$lwjgl" -Djava.awt.headless=true -Xmx3g -cp "$build/oracle:$CLASSPATH188" \
    FrameOracle188 "$assets" "$jar" "$work/frame.bin" "${1:-7}" "${3:-20}" > "$work/log" 2>&1 || { cat "$work/log" >&2; exit 1; }
./tests/high_188_frame_test "$assets" "$jar" "$work/frame.bin" "" 1
