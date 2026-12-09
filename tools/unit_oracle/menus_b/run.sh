#!/bin/sh
# Regenerates the expected values of tests/medium_menus_b_test.c (MENUS-B,
# the workstation menus): the region between its BEGIN GENERATED and END
# GENERATED marker lines, printed by MenusBOracle from Mojang's 26.3 menu
# classes run headless (the fixture: item ids and prototypes, registry keys,
# tags, enchantment definitions, recipe sets, merchant offers; then, for
# each case, the operations, what Mojang returned, the serverbound payloads
# and the menu afterwards). Two orders that follow identity hash codes in
# Mojang's output are pinned by the generator (see MenusBOracle.java), so
# every run prints the same bytes. The Java sources are in this directory;
# MenuLevel.java is the client Level they run on.
#
# Needs Java 25+ and the 26.3 client classpath (client.jar + libraries),
# which is never committed. MC_REF_CLASSPATH is either the classpath itself
# or, when it names a file, a file holding it; the default is the reference
# checkout next to this repository (or next to the main checkout when this
# is a git worktree):
#   ../mcprotocol-ref/26.3/classpath.txt
#
# Usage: tools/unit_oracle/menus_b/run.sh [--check | --write]
#   (none)   print the generated region on stdout
#   --check  regenerate and compare byte for byte with the region in the
#            test; print a diff and exit 1 on any difference
#   --write  replace the region in the test with the generated one
# A run takes about ten seconds.
set -eu

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../../.." && pwd)
HERE="$ROOT/tools/unit_oracle/menus_b"
TEST_NAME=tests/medium_menus_b_test.c
TEST="$ROOT/$TEST_NAME"
ORACLE=MenusBOracle
BEGIN='/* ---- BEGIN GENERATED: tools/unit_oracle/menus_b/run.sh (MenusBOracle, Mojang 26.3 menu classes) ---- */'
END='/* ---- END GENERATED: tools/unit_oracle/menus_b/run.sh ---- */'

MODE=print
case $# in
    0) ;;
    1)
        case $1 in
            --check) MODE=check ;;
            --write) MODE=write ;;
            *) echo "usage: $0 [--check | --write]" >&2; exit 2 ;;
        esac
        ;;
    *) echo "usage: $0 [--check | --write]" >&2; exit 2 ;;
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

# the region of the test: the lines strictly between the two markers, which
# must each appear exactly once, BEGIN first
check_markers() {
    begins=$(grep -cxF -- "$BEGIN" "$TEST" || true)
    ends=$(grep -cxF -- "$END" "$TEST" || true)
    if [ "$begins" != 1 ] || [ "$ends" != 1 ]; then
        echo "run.sh: $TEST_NAME needs exactly one BEGIN and one END GENERATED line" >&2
        exit 1
    fi
    begin_line=$(grep -nxF -- "$BEGIN" "$TEST" | cut -d: -f1)
    end_line=$(grep -nxF -- "$END" "$TEST" | cut -d: -f1)
    if [ "$begin_line" -ge "$end_line" ]; then
        echo "run.sh: $TEST_NAME has its END GENERATED line before BEGIN" >&2
        exit 1
    fi
}

if [ "$MODE" != print ]; then
    check_markers
fi

BUILD=$(mktemp -d "${TMPDIR:-/tmp}/mcmenus-b-oracle.XXXXXX")
trap 'rm -rf "$BUILD"' EXIT HUP INT TERM
mkdir "$BUILD/classes" "$BUILD/work"

javac -nowarn -encoding UTF-8 -cp "$REF_CLASSPATH" -d "$BUILD/classes" "$HERE"/*.java 2>"$BUILD/javac.log" || {
    cat "$BUILD/javac.log" >&2
    echo "run.sh: javac failed" >&2
    exit 1
}

# the game writes logs relative to the working directory: run in a new, empty one
if ! (cd "$BUILD/work" && java -Djava.awt.headless=true -cp "$REF_CLASSPATH:$BUILD/classes" \
        "$ORACLE" "$BUILD/region.c") >"$BUILD/oracle.log" 2>&1; then
    tail -n 40 "$BUILD/oracle.log" >&2
    echo "run.sh: $ORACLE failed" >&2
    exit 1
fi

case $MODE in
    print)
        cat "$BUILD/region.c"
        ;;
    check)
        awk -v begin="$BEGIN" -v end="$END" '$0 == end { inside = 0 } inside { print } $0 == begin { inside = 1 }' \
            "$TEST" >"$BUILD/committed.c"
        if cmp -s "$BUILD/committed.c" "$BUILD/region.c"; then
            echo "run.sh: $TEST_NAME region identical"
        else
            diff -u "$BUILD/committed.c" "$BUILD/region.c" | sed \
                -e "1s|^--- .*|--- $TEST_NAME (committed region)|" \
                -e "2s|^+++ .*|+++ $ORACLE output|" || true
            echo "run.sh: $TEST_NAME region differs from $ORACLE" >&2
            exit 1
        fi
        ;;
    write)
        awk -v begin="$BEGIN" -v end="$END" -v region="$BUILD/region.c" '
            $0 == begin { print; while ((getline line < region) > 0) print line; skip = 1; next }
            $0 == end { skip = 0 }
            !skip { print }' "$TEST" >"$BUILD/test.c"
        if cmp -s "$BUILD/test.c" "$TEST"; then
            echo "run.sh: $TEST_NAME region already up to date"
        else
            cat "$BUILD/test.c" >"$TEST"
            echo "run.sh: $TEST_NAME region rewritten"
        fi
        ;;
esac
