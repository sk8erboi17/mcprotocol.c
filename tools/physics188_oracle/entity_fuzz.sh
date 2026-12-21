#!/bin/sh
# Runs the vanilla 1.8.8 client and api.c on the same random entities, vehicles
# and beds.
#
#   tools/physics188_oracle/entity_fuzz.sh [FIRST_SEED [CASES [TICKS [JOBS]]]]
#
# Build tests/medium_188_entity_test first. A failing case is printed with its
# seed: ORACLE188=EntityOracle run.sh SEED 1 TICKS writes the trace of one case.
set -eu

here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)
REPLAY188=${REPLAY188:-$root/tests/medium_188_entity_test}
ORACLE188=EntityOracle
export REPLAY188 ORACLE188
exec sh "$here/fuzz.sh" "${1:-1}" "${2:-2000}" "${3:-100}" "${4:-3}"
