#!/bin/sh
# Writes the fixture that tests/medium_188_trace_test replays in `make test`:
# a few random cases of the vanilla 1.8.8 client. --check compares instead.
set -eu

here=$(cd "$(dirname "$0")" && pwd)
fixture=$(cd "$here/../.." && pwd)/tests/fixtures/physics188/random.trace.gz
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
sh "$here/run.sh" 1 40 100 2> "$work/err" > "$work/trace" || { cat "$work/err" >&2; exit 1; }
if [ "${1:-}" = --check ]; then
    gzip -dc "$fixture" | cmp - "$work/trace"
    echo "PASS physics188 fixture"
else
    gzip -9nc "$work/trace" > "$fixture"
    echo "wrote $fixture"
fi
