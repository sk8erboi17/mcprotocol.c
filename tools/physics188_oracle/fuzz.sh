#!/bin/sh
# Runs the vanilla 1.8.8 client and api.c on the same random cases.
#
#   tools/physics188_oracle/fuzz.sh [FIRST_SEED [CASES [TICKS [JOBS]]]]
#
# Build tests/medium_188_trace_test first (make test-medium-traces). Failing cases are
# printed with their seed: run.sh SEED 1 TICKS writes the trace of one case.
set -eu

here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)
first=${1:-1}
cases=${2:-2000}
ticks=${3:-200}
jobs=${4:-4}
replay=${REPLAY188:-$root/tests/medium_188_trace_test}

sh "$here/run.sh" 1 0 1 > /dev/null 2>&1 # compiles the oracle once
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
share=$(((cases + jobs - 1) / jobs))
i=0
pids=
while [ "$i" -lt "$jobs" ]; do
    (
        sh "$here/run.sh" $((first + i * share)) "$share" "$ticks" 2> "$work/$i.err" \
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
