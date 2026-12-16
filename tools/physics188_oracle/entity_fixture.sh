#!/bin/sh
# Writes the fixture that tests/medium_188_entity_test replays in `make test`:
# a few random cases of the vanilla 1.8.8 client. --check compares instead.
set -eu

here=$(cd "$(dirname "$0")" && pwd)
fixture=$(cd "$here/../.." && pwd)/tests/fixtures/entity188/random.trace.gz
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
ORACLE188=EntityOracle sh "$here/run.sh" 1 40 60 2> "$work/err" > "$work/trace" \
    || { cat "$work/err" >&2; exit 1; }
if [ "${1:-}" = --check ]; then
    gzip -dc "$fixture" | cmp - "$work/trace"
    echo "PASS entity188 fixture"
else
    mkdir -p "$(dirname "$fixture")"
    gzip -9nc "$work/trace" > "$fixture"
    echo "wrote $fixture"
fi
