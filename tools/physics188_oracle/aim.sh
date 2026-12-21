#!/bin/sh
# 1.8.8 aim oracle: World.rayTraceBlocks, the selection box and
# EntityRenderer.getMouseOver of the vanilla client against api.c (the modes
# and the trace format are in src/AimOracle.java).
#
#   tools/physics188_oracle/aim.sh run MODE FIRST_SEED COUNT [STEP [ROUNDS]]
#   tools/physics188_oracle/aim.sh fuzz MODE [FIRST_SEED [CASES [JOBS]]]
#   tools/physics188_oracle/aim.sh fixture [--check]
#
# run prints a trace; fuzz replays traces on tests/medium_188_aim_test, which
# must be built; fixture writes the traces `make test` replays, or compares
# them with a new run.
set -eu

here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)
command=$1
shift
if [ "$command" = run ]; then
    . "$here/../physics188_ref/env.sh"
    cd "$here/build" # the client logs into the current directory
    exec "$JAVA188" -XX:+DisplayVMOutputToStderr -cp "$here/build/classes:$CLASSPATH188" AimOracle "$@"
fi
(cd "$here" && mkdir -p build && cd build && sh "$here/run.sh" 1 0 1) > /dev/null 2>&1 # compiles
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

case "$command" in
fuzz)
    mode=$1
    first=${2:-1}
    cases=${3:-2000}
    jobs=${4:-3}
    replay=${REPLAY188:-$root/tests/medium_188_aim_test}
    share=$(((cases + jobs - 1) / jobs))
    i=0
    pids=
    while [ "$i" -lt "$jobs" ]; do
        (
            sh "$here/aim.sh" run "$mode" $((first + i * share)) "$share" 2> "$work/$i.err" \
                | MC_TRACE_EXPECT="$share" "$replay" - > "$work/$i.out"
        ) &
        pids="$pids $!"
        i=$((i + 1))
    done
    status=0
    for pid in $pids; do wait "$pid" || status=1; done
    cat "$work"/*.out
    if [ "$status" -ne 0 ]; then
        grep -h -A8 "^Exception" "$work"/*.err >&2 || true
    fi
    exit "$status"
    ;;
fixture)
    fixtures=$root/tests/fixtures/aim188
    mkdir -p "$fixtures"
    write() {
        sh "$here/aim.sh" run "$@" 2> "$work/err" > "$work/trace" || { cat "$work/err" >&2; exit 1; }
    }
    for mode in states worlds pick; do
        case "$mode" in
        states) write states 1 80 21 1 ;; # a part of every kind of block
        worlds) write worlds 1 6 1 150 ;;
        pick) write pick 24 24 1 8 ;;
        esac
        if [ "${1:-}" = --check ]; then
            gzip -dc "$fixtures/$mode.trace.gz" | cmp - "$work/trace"
        else
            gzip -9nc "$work/trace" > "$fixtures/$mode.trace.gz"
        fi
    done
    echo "PASS aim188 fixtures"
    ;;
*)
    echo "aim.sh: run, fuzz or fixture" >&2
    exit 2
    ;;
esac
