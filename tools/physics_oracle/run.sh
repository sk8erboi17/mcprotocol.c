#!/bin/sh
# O1 physics oracle: regenerates tests/fixtures/physics/o1/*.trace from
# tools/physics_oracle/scenarios/o1/*.scn by running Mojang's 26.3 code.
#
#   tools/physics_oracle/run.sh [scenario ...]   regenerate (all or the named ones)
#   tools/physics_oracle/run.sh --check          regenerate into a temp dir twice and
#                                                compare with the committed fixtures
#
# Needs Java 25 and the 26.3 client classpath. MCPHYS_REF (default
# ../mcprotocol-ref/26.3 next to the repository) must contain classpath.txt,
# the colon-separated client.jar + libraries list. Nothing from it is copied
# into the repository.
set -eu

here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)
ref=${MCPHYS_REF:-$(cd "$root/.." && pwd)/mcprotocol-ref/26.3}
# Worktrees live below .claude/worktrees; fall back to the main checkout's sibling.
if [ ! -f "$ref/classpath.txt" ]; then
    main_root=$(git -C "$root" rev-parse --path-format=absolute --git-common-dir 2>/dev/null | sed 's#/\.git$##' || true)
    if [ -n "$main_root" ] && [ -f "$main_root/../mcprotocol-ref/26.3/classpath.txt" ]; then
        ref=$(cd "$main_root/../mcprotocol-ref/26.3" && pwd)
    fi
fi
if [ ! -f "$ref/classpath.txt" ]; then
    echo "run.sh: $ref/classpath.txt not found (set MCPHYS_REF)" >&2
    exit 2
fi
classpath=$(cat "$ref/classpath.txt")
scenarios="$here/scenarios/o1"
fixtures="$root/tests/fixtures/physics/o1"
build="$here/build"
classes="$build/classes"

rm -rf "$classes"
mkdir -p "$classes"
javac -nowarn -XDsuppressNotes -encoding UTF-8 -cp "$classpath" -d "$classes" "$here"/src/*.java

oracle() {
    java -Xss4m -cp "$classes:$classpath" PhysicsOracle "$@"
}

if [ "${1:-}" = "--check" ]; then
    first="$build/check-1"
    second="$build/check-2"
    rm -rf "$first" "$second"
    oracle "$scenarios" "$first" >/dev/null 2>"$build/check-1.log" || { cat "$build/check-1.log" >&2; exit 1; }
    oracle "$scenarios" "$second" >/dev/null 2>"$build/check-2.log" || { cat "$build/check-2.log" >&2; exit 1; }
    status=0
    if ! diff -r "$first" "$second" >/dev/null; then
        echo "FAIL oracle is not deterministic (two runs differ)" >&2
        status=1
    fi
    for trace in "$first"/*.trace; do
        name=$(basename "$trace")
        if ! cmp -s "$trace" "$fixtures/$name"; then
            echo "FAIL $name differs from the committed fixture" >&2
            status=1
        fi
    done
    for fixture in "$fixtures"/*.trace; do
        [ -e "$fixture" ] || continue
        if [ ! -e "$first/$(basename "$fixture")" ]; then
            echo "FAIL $(basename "$fixture") has no scenario" >&2
            status=1
        fi
    done
    if [ "$status" -eq 0 ]; then
        echo "PASS physics oracle o1 ($(ls "$first" | wc -l | tr -d ' ') traces, byte-identical, deterministic)"
    fi
    exit "$status"
fi

mkdir -p "$fixtures"
oracle "$scenarios" "$fixtures" "$@"
