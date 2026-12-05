#!/bin/sh
# Build and run every unit test headless (POSIX + libc only, no LVGL, no SDL).
#
#   tests/run.sh                 # run all
#   tests/run.sh test_xt_load.c  # run one
#
# Each test_*.c links against the whole framework + vendored cJSON. Exit status
# is non-zero if any test fails. Run from the repository root.

set -eu

here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/.." && pwd)
cd "$root"

CFLAGS="-std=c99 -D_DEFAULT_SOURCE -Wall -Wextra -Werror"
INC="-Itests -Icommon -Ipms -Iwms -Iams -Ifeature \
     -Iruntimes -Iruntimes/json -Iruntimes/native -Itests/vendor/cJSON"

FW_SRC=$(find common pms wms ams feature runtimes -name '*.c' | sort)
COMMON_SRC="tests/vendor/cJSON/cJSON.c"
OUT="${TMPDIR:-/tmp}/xt_fw_tests.$$"
mkdir -p "$OUT"
trap 'rm -rf "$OUT"' EXIT

if [ "$#" -gt 0 ]; then
    tests="$*"
else
    tests=$(cd "$here" && ls test_*.c)
fi

fail=0
for t in $tests; do
    name=$(basename "$t" .c)
    echo "==== $name ===="
    # shellcheck disable=SC2086
    if ! gcc $CFLAGS $INC "tests/$t" tests/xt_fakes.c $FW_SRC $COMMON_SRC -o "$OUT/$name"; then
        echo "BUILD FAILED: $name"
        fail=1
        continue
    fi
    if ! "$OUT/$name"; then
        fail=1
    fi
done

[ "$fail" -eq 0 ] && echo "ALL TESTS PASSED" || echo "SOME TESTS FAILED"
exit "$fail"