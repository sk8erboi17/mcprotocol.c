#!/bin/sh
# Regenerates the tables of tests/medium_hash_test.c that come from the 26.3
# client: everything between the lines
#   /* ---- BEGIN GENERATED hash tables: tools/unit_oracle/hash/run.sh ---- */
#   /* ---- END GENERATED hash tables ---- */
# (hash_vectors, key_vectors, tag_vectors, equal_vectors, stack_vectors,
# java_fp_vectors and the HASH_PRIMITIVE_* values). HashTables.java computes
# every value with Mojang code (java_fp_vectors with the JDK's
# Double.toString / Float.toString); see its header for each table.
#
# Recomputed from scratch: every hash, "E" / "D" result, stream encoding,
# registry key and id, tag, equality, stack byte string and primitive, and
# the rows drawn from item prototypes, variant registries, enum ids,
# Random(777) malformed UTF-8 and Random(26) floating point values.
# Carried as data (inputs only, in this directory):
#   samples.txt       the component values (SNBT and stream hex) and the
#                     @eq pairs;
#   stacks.txt        the stacks of stack_vectors;
#   mutated.txt       the 700 mutated stream values of hash_vectors, drawn
#                     once from a fuzz run that cannot be repeated from
#                     Mojang code alone (their results are recomputed);
#   mutated_keys.txt  the 73 identifiers the other values of that fuzz run
#                     named (their registry rows are recomputed).
# Outside the generated region, test_java_double's cases[] and the byte
# arrays of test_patch_editing and test_errors are hand-written checks of
# the C code.
#
# Needs Java 25+ and the 26.3 client classpath (client.jar + libraries),
# which is never committed. MC_REF_CLASSPATH is either the classpath itself
# or, when it names a file, a file holding it; the default is the reference
# checkout next to this repository (or next to the main checkout when this
# is a git worktree):
#   ../mcprotocol-ref/26.3/classpath.txt
# One run takes about 15 seconds.
#
# Usage: tools/unit_oracle/hash/run.sh [--check | --write]
#   (no option)  prints the region, marker lines included, to stdout
#   --check      compares it byte for byte with the region in the test:
#                prints "identical" and exits 0, or prints a diff and exits 1
#   --write      replaces the region in the test
#
# Identity hash codes: the order of the item prototype rows and of the
# enchantments inside a few values (ItemEnchantments, also in a stack
# patch) follows the JVM's identity hash codes, which the main thread hands
# out in sequence: they depend on everything it did before, down to the
# classes the JVM loads to verify HashTables. The committed tables were made
# with Oracle GraalVM 25.0.4 in a working directory holding a previous
# run's logs/latest.log, which log4j rolls over at startup; every run here
# starts the same way, in a fresh directory holding a one-line
# logs/latest.log (from an empty one, about 40 lines come out in another
# order). Another JVM, other inputs or another shape of HashTables.java
# (see its header) can move those rows and entries: the values stay the
# client's, but --check then reports the moved lines.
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
HERE="$ROOT/tools/unit_oracle/hash"
TEST="$ROOT/tests/medium_hash_test.c"
BEGIN_MARK='/* ---- BEGIN GENERATED hash tables: tools/unit_oracle/hash/run.sh ---- */'
END_MARK='/* ---- END GENERATED hash tables ---- */'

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

# the region of the test, marker lines included
test_region() {
    awk -v begin="$BEGIN_MARK" -v end="$END_MARK" '
        $0 == begin { inside = 1 }
        inside { print }
        $0 == end { inside = 0 }
    ' "$TEST"
}

if [ "$MODE" != print ]; then
    begins=$(grep -cxF "$BEGIN_MARK" "$TEST" || true)
    ends=$(grep -cxF "$END_MARK" "$TEST" || true)
    if [ "$begins" != 1 ] || [ "$ends" != 1 ]; then
        echo "run.sh: $TEST needs one BEGIN and one END GENERATED hash tables line" >&2
        exit 2
    fi
fi

BUILD=$(mktemp -d "${TMPDIR:-/tmp}/mchash-tables.XXXXXX")
trap 'rm -rf "$BUILD"' EXIT HUP INT TERM
mkdir "$BUILD/classes" "$BUILD/bin" "$BUILD/work" "$BUILD/work/logs"

javac -nowarn -encoding UTF-8 -cp "$REF_CLASSPATH" -d "$BUILD/classes" "$HERE/HashTables.java"

# The game writes logs relative to the working directory: a fresh one, set
# up as the committed tables' run found it (see "Identity hash codes").
echo "previous run" >"$BUILD/work/logs/latest.log"
# For every stream value whose NBT it cannot read (the malformed custom_name
# strings, among others) NbtIo builds a crash report, whose SystemReport
# asks OSHI for the hardware; on macOS OSHI runs system_profiler, about a
# minute in all. A no-op one first on PATH skips that; the tables come out
# the same with the real one.
printf '#!/bin/sh\nexit 0\n' >"$BUILD/bin/system_profiler"
chmod +x "$BUILD/bin/system_profiler"

if ! (cd "$BUILD/work" && PATH="$BUILD/bin:$PATH" java -Djava.awt.headless=true \
        -cp "$REF_CLASSPATH:$BUILD/classes" HashTables "$HERE" "$BUILD/region.c") \
        >"$BUILD/work/generator.log" 2>&1; then
    tail -n 40 "$BUILD/work/generator.log" >&2
    echo "run.sh: HashTables failed" >&2
    exit 1
fi
rejected=$(grep -c "SAMPLE FAIL" "$BUILD/work/generator.log" || true)
echo "run.sh: $rejected lines of samples.txt rejected by their Codec (no row)" >&2
{
    echo "$BEGIN_MARK"
    cat "$BUILD/region.c"
    echo "$END_MARK"
} >"$BUILD/generated.c"

case $MODE in
print)
    cat "$BUILD/generated.c"
    ;;
check)
    test_region >"$BUILD/test-region.c"
    if cmp -s "$BUILD/test-region.c" "$BUILD/generated.c"; then
        echo identical
        exit 0
    fi
    (cd "$BUILD" && diff -u test-region.c generated.c) || true
    echo "run.sh: the GENERATED region of $TEST differs from the regenerated one" >&2
    exit 1
    ;;
write)
    awk -v begin="$BEGIN_MARK" -v end="$END_MARK" -v generated="$BUILD/generated.c" '
        $0 == begin {
            while ((getline text < generated) > 0) print text
            skipping = 1
            next
        }
        skipping && $0 == end { skipping = 0; next }
        skipping { next }
        { print }
    ' "$TEST" >"$BUILD/test.c"
    cat "$BUILD/test.c" >"$TEST"
    echo "run.sh: GENERATED region of $TEST replaced"
    ;;
esac
