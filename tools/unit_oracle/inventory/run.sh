#!/bin/sh
# Regenerates the expected values of tests/medium_inventory_test.c that come
# from the 26.3 client: every region between a line
#   /* ---- BEGIN GENERATED expected: tools/unit_oracle/inventory/run.sh [<section>] ---- */
# and the next line
#   /* ---- END GENERATED expected ---- */
# (one region per test function: the item ids, ItemStack encodings and
# comparisons, decodes, Identifier.parse results, Inventory and
# ItemCooldowns values, and for each clientbound packet the body and the
# error the C code must report, with the state the packet leaves behind).
# InventoryUnitOracle.java computes them with Mojang code: the item stack and
# packet STREAM_CODECs, Inventory, InventoryMenu, MerchantMenu,
# ItemCooldowns, ClientRecipeContainer, RegistryDataCollector,
# FeatureFlags and the vanilla enchantments, driven as the client's packet
# handlers drive them (see its header). The malformed bodies the test makes
# up are assembled there too, so their outcome is Mojang's as well. Outside
# the regions, the test checks the C API itself (argument checks, NULL
# results, the packet sink, storage details).
#
# Needs Java 25+ and the 26.3 client classpath (client.jar + libraries),
# which is never committed. MC_REF_CLASSPATH is either the classpath itself
# or, when it names a file, a file holding it; the default is the reference
# checkout next to this repository (or next to the main checkout when this
# is a git worktree):
#   ../mcprotocol-ref/26.3/classpath.txt
# One run takes about 10 seconds, most of it javac and the game's Bootstrap.
#
# Usage: tools/unit_oracle/inventory/run.sh            print the regions
#        tools/unit_oracle/inventory/run.sh --check    compare them with the
#                                                      test byte for byte
#                                                      (diff, exit 1 on any
#                                                      difference)
#        tools/unit_oracle/inventory/run.sh --write    replace them in the
#                                                      test
set -eu

MODE="print"
case ${1:-} in
    "") ;;
    --check) MODE="check" ;;
    --write) MODE="write" ;;
    *)
        echo "usage: $0 [--check | --write]" >&2
        exit 2
        ;;
esac

ROOT=$(CDPATH='' cd -- "$(dirname -- "$0")/../../.." && pwd)
HERE="$ROOT/tools/unit_oracle/inventory"
TEST="$ROOT/tests/medium_inventory_test.c"
BEGIN_PREFIX='/* ---- BEGIN GENERATED expected: tools/unit_oracle/inventory/run.sh ['
END_MARK='/* ---- END GENERATED expected ---- */'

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

# the regions of the test, marker lines included, in file order
committed_regions() {
    awk -v begin="$BEGIN_PREFIX" -v end="$END_MARK" '
        index($0, begin) == 1 {
            if (inside) { print "run.sh: BEGIN line " NR " inside a region" > "/dev/stderr"; exit 3 }
            inside = 1; regions++
        }
        inside { print }
        $0 == end {
            if (!inside) { print "run.sh: END line " NR " outside a region" > "/dev/stderr"; exit 3 }
            inside = 0
        }
        END {
            if (inside) { print "run.sh: unterminated region" > "/dev/stderr"; exit 3 }
            if (regions == 0) { print "run.sh: no GENERATED expected region" > "/dev/stderr"; exit 3 }
        }
    ' "$TEST"
}

BUILD=$(mktemp -d "${TMPDIR:-/tmp}/mcinv-unit.XXXXXX")
trap 'rm -rf "$BUILD"' EXIT HUP INT TERM
mkdir "$BUILD/classes" "$BUILD/work"

javac -nowarn -encoding UTF-8 -cp "$REF_CLASSPATH" -d "$BUILD/classes" "$HERE/InventoryUnitOracle.java"

# The game writes logs relative to the working directory: an empty one.
if ! (cd "$BUILD/work" && java -Djava.awt.headless=true \
        -cp "$REF_CLASSPATH:$BUILD/classes" InventoryUnitOracle "$BUILD/regions.c") \
        >"$BUILD/generator.log" 2>&1; then
    tail -n 40 "$BUILD/generator.log" >&2
    echo "run.sh: InventoryUnitOracle failed" >&2
    exit 1
fi

case $MODE in
    print)
        cat "$BUILD/regions.c"
        ;;
    check)
        committed_regions >"$BUILD/committed.c"
        if diff -u "$BUILD/committed.c" "$BUILD/regions.c" >"$BUILD/regions.diff"; then
            echo "identical"
        else
            cat "$BUILD/regions.diff"
            echo "run.sh: the generated regions differ from $TEST" >&2
            exit 1
        fi
        ;;
    write)
        committed_regions >/dev/null
        # each region of the test replaced by the generated region with the
        # same BEGIN line; every BEGIN line must appear once on each side
        awk -v begin="$BEGIN_PREFIX" -v end="$END_MARK" -v regions="$BUILD/regions.c" '
            BEGIN {
                while ((getline line < regions) > 0) {
                    if (index(line, begin) == 1) { key = line; generated[key] = ""; count++ }
                    else if (line == end) { key = "" }
                    else if (key != "") { generated[key] = generated[key] line "\n" }
                }
            }
            index($0, begin) == 1 {
                if (!($0 in generated)) { print "run.sh: no generated region for " $0 > "/dev/stderr"; exit 3 }
                if ($0 in used) { print "run.sh: region twice in the test: " $0 > "/dev/stderr"; exit 3 }
                used[$0] = 1; replaced++
                print
                printf "%s", generated[$0]
                skip = 1
                next
            }
            $0 == end { skip = 0 }
            !skip { print }
            END {
                if (replaced != count) {
                    print "run.sh: the test has " replaced " regions, the generator wrote " count > "/dev/stderr"
                    exit 3
                }
            }
        ' "$TEST" >"$BUILD/test.c"
        cat "$BUILD/test.c" >"$TEST"
        committed_regions >"$BUILD/committed.c"
        if ! cmp -s "$BUILD/committed.c" "$BUILD/regions.c"; then
            echo "run.sh: the test's regions are not in the generator's order" >&2
            exit 1
        fi
        echo "run.sh: wrote the generated regions into $TEST"
        ;;
esac
