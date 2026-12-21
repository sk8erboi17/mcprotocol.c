#!/bin/sh
# The vanilla 1.8.8 client against api.c for what the packets do, in three parts:
#   chunk    the world: terrain, light, block changes, border (ChunkOracle)
#   player   the packets of the local player, between ticks (PlayerOracle)
#   session  a whole connection to a scripted server on 127.0.0.1 (SessionOracle)
#
#   session.sh trace PART FIRST_SEED CASES STEPS > trace
#   session.sh fuzz PART FIRST_SEED CASES STEPS JOBS
#   session.sh fixture [--check]       tests/fixtures/PART188, what `make test` replays
#
# fuzz needs tests/medium_188_PART_test (make test-medium-traces builds them).
set -eu

here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)
. "$here/../physics188_ref/env.sh"
stubs="$here/build/lwjgl"

compile() {
    sh "$here/run.sh" 1 0 1 > /dev/null # the classes of src
    mkdir -p "$stubs"
    "$JAVAC188" -nowarn -encoding UTF-8 -d "$stubs" $(find "$here/lwjgl" -name '*.java')
}

# loadWorld asks for a garbage collection each time; the stand-ins for LWJGL
# have to come from another loader than its sealed packages. What the VM itself
# prints (a warning, a thread dump) must not land in the trace.
trace() {
    case $1 in
        chunk) class=ChunkOracle ;;
        player) class=PlayerOracle ;;
        session) class=SessionOracle ;;
        *) echo "unknown part $1" >&2; return 2 ;;
    esac
    shift
    "$JAVA188" -XX:+DisplayVMOutputToStderr -XX:+DisableExplicitGC -Djava.awt.headless=true -Xbootclasspath/a:"$stubs" \
        -cp "$here/build/classes:$CLASSPATH188" "$class" "$@"
}

fuzz() {
    part=$1 first=$2 cases=$3 steps=$4 jobs=$5
    replay="$root/tests/medium_188_${part}_test"
    share=$(((cases + jobs - 1) / jobs))
    i=0
    pids=
    while [ "$i" -lt "$jobs" ]; do
        (
            trace "$part" $((first + i * share)) "$share" "$steps" 2> "$work/$i.err" \
                | MC_TRACE_EXPECT="$share" "$replay" - > "$work/$i.out" 2>&1
        ) &
        pids="$pids $!"
        i=$((i + 1))
    done
    status=0
    for pid in $pids; do wait "$pid" || status=1; done
    cut -c1-1000 "$work"/*.out
    if [ "$status" -ne 0 ]; then cut -c1-300 "$work"/*.err | head -40 >&2; fi
    return "$status"
}

fixture() {
    trace "$2" $3 2> "$work/err" > "$work/trace" || { cat "$work/err" >&2; exit 1; }
    file="$root/tests/fixtures/${2}188/random.trace.gz"
    if [ "$1" = --check ]; then
        gzip -dc "$file" | cmp - "$work/trace"
        echo "PASS ${2}188 fixture"
    else
        mkdir -p "$(dirname "$file")"
        gzip -9nc "$work/trace" > "$file"
        echo "wrote $file"
    fi
}

command=${1:-}
[ $# -eq 0 ] || shift
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
cd "$work" # the client writes logs/latest.log where it runs
compile
case $command in
    trace) trace "$@" ;;
    fuzz) fuzz "$@" ;;
    fixture)
        fixture "${1:-}" chunk "1 4 25"
        fixture "${1:-}" player "1 20 40"
        fixture "${1:-}" session "20001 10 25"
        ;;
    *) sed -n '2,12p' "$0" >&2; exit 2 ;;
esac
