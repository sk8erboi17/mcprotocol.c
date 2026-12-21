#!/bin/sh
# Pistons of the vanilla 1.8.8 client (src/PistonOracle.java) against api.c.
#
#   pistons.sh run FIRST_SEED COUNT TICKS [raw] > trace
#   pistons.sh fuzz [FIRST_SEED [CASES [TICKS [JOBS]]]]
#   pistons.sh fixture [--check]
#
# fuzz builds tests/medium_188_piston_test.c with the internals of api.c, to
# compare the boxes of the moving blocks too, and plays half of the cases with
# raw block writes. run SEED 1 TICKS [raw] writes the trace of a failing case.
set -eu

here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)
. "$here/../physics188_ref/env.sh"

oracle() {
    "$JAVA188" -XX:+UseSerialGC -XX:+DisplayVMOutputToStderr -cp "$here/build/classes:$CLASSPATH188" PistonOracle "$@"
}

command=${1:-}
[ $# -eq 0 ] || shift
case "$command" in run|fuzz|fixture) ;; *) sed -n '2,11p' "$0" >&2; exit 2 ;; esac
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
cd "$work" # the game writes its logs directory here
sh "$here/run.sh" 1 0 1 > /dev/null 2> "$work/err" || { cat "$work/err" >&2; exit 1; } # compiles

case "$command" in
run)
    oracle "$@"
    ;;
fixture)
    fixture="$root/tests/fixtures/piston188/random.trace.gz"
    oracle 1 40 100 2> "$work/err" > "$work/trace" || { cat "$work/err" >&2; exit 1; }
    if [ "${1:-}" = --check ]; then
        gzip -dc "$fixture" | cmp - "$work/trace"
        echo "PASS piston188 fixture"
    else
        mkdir -p "$(dirname "$fixture")"
        gzip -9nc "$work/trace" > "$fixture"
        echo "wrote $fixture"
    fi
    ;;
fuzz)
    first=${1:-1}
    cases=${2:-2000}
    ticks=${3:-200}
    jobs=${4:-4}
    ${CC:-cc} -O1 -std=c11 -DMC188_PISTON_INTERNALS -I"$root" \
        "$root/tests/medium_188_piston_test.c" -lz -o "$work/replay"
    share=$(((cases + jobs * 2 - 1) / (jobs * 2)))
    status=0
    for mode in "" raw; do
        i=0
        pids=
        while [ "$i" -lt "$jobs" ]; do
            (
                oracle $((first + i * share)) "$share" "$ticks" $mode 2> "$work/$i.err" \
                    | MC_TRACE_EXPECT="$share" "$work/replay" - > "$work/$i.out"
            ) &
            pids="$pids $!"
            i=$((i + 1))
        done
        for pid in $pids; do wait "$pid" || status=1; done
        cat "$work"/*.out
        [ "$status" -eq 0 ] || grep -h -A8 "^Exception" "$work"/*.err >&2 || true
        first=$((first + jobs * share))
    done
    exit "$status"
    ;;
esac
