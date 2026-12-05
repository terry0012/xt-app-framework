#!/bin/sh
# Build and run every frameworks/ unit test headless (no LVGL, no SDL).
#
#   tests/frameworks/run.sh            # run all
#   tests/frameworks/run.sh test_xt_load.c   # run one
#
# Each test_*.c links against the whole framework + cJSON + the Linux HAL and
# the shared fakes. Exit status is non-zero if any test fails.

set -eu

here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)
cd "$root"

CFLAGS="-std=c99 -D_DEFAULT_SOURCE -Wall -Wextra -Werror"
INC="-Itests/frameworks -Iframeworks -Iframeworks/common -Iframeworks/pms \
     -Iframeworks/runtimes -Iframeworks/runtimes/json -Iframeworks/runtimes/native \
     -Iframeworks/feature -Iframeworks/wms -Iframeworks/ams \
     -Ithird_party/cJSON -Iplatform"

FW_SRC=$(find frameworks -name '*.c' | sort)
COMMON_SRC="tests/frameworks/xt_test_os.c third_party/cJSON/cJSON.c platform/linux/hal_storage_impl.c platform/hal/hal_registry.c"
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
    if ! gcc $CFLAGS $INC "tests/frameworks/$t" tests/frameworks/xt_fakes.c $FW_SRC $COMMON_SRC -o "$OUT/$name"; then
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