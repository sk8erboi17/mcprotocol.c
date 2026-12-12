#!/bin/sh
# Generates the expected values of tests/medium_gamemode_test.c that come
# from Mojang code: its GENERATED regions (GamemodeUnitOracle.java, compiled
# with tools/inventory_oracle/OracleEnv.java), in file order:
#   ids          item and mob effect registry ids
#   orders       Int2ObjectOpenHashMap put/forEach orders of fastutil 8.5.18
#   packets      serverbound packet bodies, each Mojang packet encoded with
#                its STREAM_CODEC
#   use_classes  the declaring class of Item.use per item
#   throws       ItemStack.use of thrown items on a client-side player: the
#                stack left, the cooldown, the component patch bytes
#   uses         ItemStack.use of the other modelled Item.use overrides
#                (firework rocket, fishing rod, empty map, food on a stick,
#                knowledge book): the result, the stack left, the cooldown
#   fluids       BucketItem.use and BottleItem.use, case by case and over
#                every block state
#   eggs         SpawnEggItem.use and useOn
#   boats        BoatItem.use
#   pads         PlaceOnWaterBlockItem.use
#   consume      Consumable.onConsume at once and after entity event 9,
#                equipment swaps from a stack, LivingEntity.addEffect chains
#   masters      the own use of the GameMasterBlocks by permission level
#
# Needs Java 25+ and the 26.3 client classpath (client.jar + libraries),
# which is never committed. MC_REF_CLASSPATH is either the classpath itself
# or, when it names a file, a file holding it; the default is the reference
# checkout next to this repository (or next to the main checkout when this
# is a git worktree):
#   ../mcprotocol-ref/26.3/classpath.txt
# A run takes about 10 seconds (it loads the vanilla data pack).
#
# Usage: tools/unit_oracle/gamemode/run.sh [--check | --write]
#   (no option)  prints the regions, marker lines included, to stdout
#   --check      compares them byte for byte with the regions in the test:
#                prints "identical" and exits 0, or prints a diff and exits 1
#   --write      replaces the regions in the test
set -eu

MODE=print
case ${1:-} in
    "") ;;
    --check) MODE=check ;;
    --write) MODE=write ;;
    *)
        echo "usage: $0 [--check | --write]" >&2
        exit 2
        ;;
esac

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../../.." && pwd)
TEST="$ROOT/tests/medium_gamemode_test.c"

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

BUILD=$(mktemp -d "${TMPDIR:-/tmp}/mcgamemode-unit.XXXXXX")
trap 'rm -rf "$BUILD"' EXIT HUP INT TERM
mkdir "$BUILD/classes" "$BUILD/work"

javac -nowarn -encoding UTF-8 -cp "$REF_CLASSPATH" -d "$BUILD/classes" \
    "$ROOT/tools/unit_oracle/gamemode/GamemodeUnitOracle.java" \
    "$ROOT/tools/inventory_oracle/OracleEnv.java"

# The game writes logs and caches relative to the working directory: the
# oracle runs in a new, empty one.
if ! (cd "$BUILD/work" && java -Djava.awt.headless=true \
        -cp "$REF_CLASSPATH:$BUILD/classes" GamemodeUnitOracle "$BUILD/generated.c") \
        >"$BUILD/oracle.log" 2>&1; then
    tail -n 40 "$BUILD/oracle.log" >&2
    echo "run.sh: GamemodeUnitOracle failed" >&2
    exit 1
fi

case $MODE in
print)
    cat "$BUILD/generated.c"
    ;;
check)
    # every GENERATED region of the test, marker lines included, in file order
    awk '/^\/\* ---- BEGIN GENERATED /{inside = 1} inside {print} /^\/\* ---- END GENERATED /{inside = 0}' \
        "$TEST" >"$BUILD/test-regions.c"
    if cmp -s "$BUILD/test-regions.c" "$BUILD/generated.c"; then
        echo identical
        exit 0
    fi
    (cd "$BUILD" && diff -u test-regions.c generated.c) || true
    echo "run.sh: the GENERATED regions of $TEST differ from the regenerated ones" >&2
    exit 1
    ;;
write)
    # Each region of the test is replaced by the generated region of the
    # same name. Nothing is written unless the test holds the generated
    # regions, in the same order.
    if ! awk -v generated="$BUILD/generated.c" -v output="$BUILD/test.c" '
        function region_name(text, fields) {
            split(text, fields, " ")
            sub(/:$/, "", fields[5])
            return fields[5]
        }
        BEGIN {
            count = 0
            name = ""
            while ((getline text < generated) > 0) {
                if (text ~ /^\/\* ---- BEGIN GENERATED /) {
                    name = region_name(text)
                    order[++count] = name
                    size[name] = 0
                }
                if (name != "") lines[name, ++size[name]] = text
                if (text ~ /^\/\* ---- END GENERATED /) name = ""
            }
            close(generated)
            found = 0
            skipping = 0
            bad = 0
        }
        /^\/\* ---- BEGIN GENERATED / {
            name = region_name($0)
            if (skipping || ++found > count || order[found] != name) bad = 1
            for (i = 1; i <= size[name]; i++) print lines[name, i] > output
            skipping = 1
            next
        }
        skipping && /^\/\* ---- END GENERATED / { skipping = 0; next }
        skipping { next }
        { print > output }
        END { if (bad || skipping || found != count) exit 1 }' "$TEST"; then
        echo "run.sh: $TEST does not hold the generated regions; nothing written" >&2
        exit 1
    fi
    cat "$BUILD/test.c" >"$TEST"
    echo "run.sh: GENERATED regions of $TEST replaced"
    ;;
esac
