#!/bin/sh
# O1 oracle of the HIGH entity models: regenerates
#   schema/derived/777-entity-models.json   every model layer of LayerDefinitions (ExtractLayers)
#   tests/fixtures/entitymodel/entitymodel.trace   baked geometry of tools/entity_model_oracle/layers.txt and
#                                           Model.setupAnim poses of tools/entity_model_oracle/anims.txt
# by running Mojang's 26.3 model classes. Only numbers are written. Then
# tools/entity_model_gen.py rewrites the model tables of render.m.
#
#   tools/entity_model_oracle/run.sh            regenerate everything
#   tools/entity_model_oracle/run.sh --check    regenerate twice and compare with the committed files
#
# Needs Java 25+ and the 26.3 client classpath (never committed): either the
# classpath in MC_REF_CLASSPATH (or a file holding it) or the reference
# checkout ../mcprotocol-ref/26.3/classpath.txt next to the repository (or
# next to the main checkout when this is a git worktree).
set -eu

ROOT=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
PYTHON=${PYTHON:-python3}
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
LAYERS_JSON="$ROOT/schema/derived/777-entity-models.json"
FIXTURE="$ROOT/tests/fixtures/entitymodel/entitymodel.trace"
BUILD=$(mktemp -d "${TMPDIR:-/tmp}/mc777-entity-model.XXXXXX")
trap 'rm -rf "$BUILD"' EXIT HUP INT TERM

javac -nowarn -XDsuppressNotes -encoding UTF-8 -cp "$REF_CLASSPATH" -d "$BUILD" \
    "$ROOT/tools/entity_model_oracle/ExtractLayers.java" \
    "$ROOT/tools/entity_model_oracle/EntityModelOracle.java"

extract() {
    (cd "$BUILD" && java -Xss4m -Djava.awt.headless=true -cp "$REF_CLASSPATH:$BUILD" ExtractLayers "$1") >/dev/null
}
oracle() {
    (cd "$BUILD" && java -Xss4m -Djava.awt.headless=true -Dentity.anims="$ROOT/tools/entity_model_oracle/anims.txt" \
        -cp "$REF_CLASSPATH:$BUILD" EntityModelOracle "$ROOT/tools/entity_model_oracle/layers.txt" "$1") >/dev/null
}

if [ "${1:-}" = "--check" ]; then
    extract "$BUILD/one.json"
    extract "$BUILD/two.json"
    cmp -s "$BUILD/one.json" "$BUILD/two.json" || { echo "FAIL extractor is not deterministic" >&2; exit 1; }
    cmp -s "$BUILD/one.json" "$LAYERS_JSON" || { echo "FAIL $LAYERS_JSON differs from the extractor" >&2; exit 1; }
    oracle "$BUILD/one.trace"
    oracle "$BUILD/two.trace"
    cmp -s "$BUILD/one.trace" "$BUILD/two.trace" || { echo "FAIL oracle is not deterministic" >&2; exit 1; }
    cmp -s "$BUILD/one.trace" "$FIXTURE" || { echo "FAIL $FIXTURE differs from the oracle" >&2; exit 1; }
    echo "entity model oracle: files are up to date"
    exit 0
fi
extract "$BUILD/layers.json"
cp "$BUILD/layers.json" "$LAYERS_JSON"
mkdir -p "$(dirname "$FIXTURE")"
oracle "$BUILD/entitymodel.trace"
cp "$BUILD/entitymodel.trace" "$FIXTURE"
echo "wrote $LAYERS_JSON and $FIXTURE"
if [ -z "${MC_EXTRACT_ONLY:-}" ] && [ -f "$ROOT/tools/entity_model_gen.py" ]; then
    "$PYTHON" "$ROOT/tools/entity_model_gen.py"
fi
