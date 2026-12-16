#!/bin/sh
# 1.8.8 inventory and hands oracle: the vanilla client's own containers,
# PlayerControllerMP and Minecraft.runTick input, without a window, print traces
# (the formats are in src/InventoryOracle.java and src/HandsOracle.java) that
# tests/medium_188_inventory_test replays on api.c.
#
#   inventory.sh trace KIND FIRST_SEED COUNT STEPS > trace
#   inventory.sh fuzz KIND [FIRST_SEED [CASES [STEPS [JOBS]]]]
#   inventory.sh fixture [--check]
#
# KIND is window (clicks in every window), dig (breaking blocks), place (using
# every item on every block), use (place with light, block entities and other
# dimensions) or touch (use among other entities, which it also clicks, rides and
# leashes). fuzz needs tests/medium_188_inventory_test (make test-medium-traces builds it); a failing
# case is printed with its seed.
set -eu

here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)
. "$here/../physics188_ref/env.sh"
classes="$here/build/classes"
boot="$here/build/boot"

trace() {
    kind=$1
    shift
    case $kind in
    window) set -- InventoryOracle "$@" ;;
    dig | place | use | touch) set -- HandsOracle "$@" "$kind" ;;
    *) echo "unknown kind: $kind" >&2; return 2 ;;
    esac
    # of ../lwjgl only the clock: the events go through the real classes
    "$JAVA188" -XX:+DisplayVMOutputToStderr -Xbootclasspath/a:"$boot" -XX:+DisableExplicitGC -cp "$classes:$CLASSPATH188" "$@"
}

build() {
    sh "$here/run.sh" 1 0 1 > /dev/null # compiles src/*.java
    clock="$here/lwjgl/org/lwjgl/Sys.java"
    if [ ! -f "$boot/.stamp" ] || [ "$clock" -nt "$boot/.stamp" ]; then
        rm -rf "$boot"
        mkdir -p "$boot"
        "$JAVAC188" -nowarn -d "$boot" "$clock" >&2
        touch "$boot/.stamp"
    fi
}

command=${1:-}
[ $# -gt 0 ] && shift
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
cd "$work" # the client writes its logs/ where it runs
case $command in
trace)
    build
    trace "$@"
    ;;
fuzz)
    kind=${1:?window, dig, place, use or touch}
    first=${2:-1}
    cases=${3:-2000}
    steps=${4:-80}
    jobs=${5:-3}
    replay=${REPLAY188:-$root/tests/medium_188_inventory_test}
    build
    share=$(((cases + jobs - 1) / jobs))
    i=0
    pids=
    while [ "$i" -lt "$jobs" ]; do
        (
            trace "$kind" $((first + i * share)) "$share" "$steps" 2> "$work/$i.err" \
                | MC_TRACE_EXPECT="$share" "$replay" - > "$work/$i.out"
        ) &
        pids="$pids $!"
        i=$((i + 1))
    done
    status=0
    for pid in $pids; do wait "$pid" || status=1; done
    cat "$work"/*.out
    [ "$status" -eq 0 ] || grep -h -A8 "^Exception" "$work"/*.err >&2 || true
    exit "$status"
    ;;
fixture)
    build
    for spec in "window 1 60 40" "dig 1 20 60" "place 1 60 60" "use 1 30 60" "touch 1 60 60"; do
        kind=${spec%% *}
        fixture="$root/tests/fixtures/inventory188/$kind.trace.gz"
        # shellcheck disable=SC2086
        trace $spec 2> "$work/err" > "$work/$kind" || { cat "$work/err" >&2; exit 1; }
        if [ "${1:-}" = --check ]; then
            gzip -dc "$fixture" | cmp - "$work/$kind"
            echo "PASS inventory188 fixture $kind"
        else
            mkdir -p "$(dirname "$fixture")"
            gzip -9nc "$work/$kind" > "$fixture"
            echo "wrote $fixture"
        fi
    done
    ;;
*)
    sed -n '2,17p' "$0" >&2
    exit 2
    ;;
esac
