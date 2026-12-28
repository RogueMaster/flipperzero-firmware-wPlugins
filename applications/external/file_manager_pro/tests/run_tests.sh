#!/bin/sh
# Builds the host test harness with AddressSanitizer + UBSan, runs every suite
# against a throwaway fake SD card, and (re)generates the screenshots.
#
#   ./run_tests.sh            compile, run all tests, refresh docs/screenshots
#   ./run_tests.sh --no-shots compile and run tests only
#
# Nothing outside the temporary directory created below is written by the
# tests themselves: "storage" paths like /ext/docs live under $TMPROOT, never on
# the real filesystem root.
set -eu

HERE=$(cd "$(dirname "$0")" && pwd)
APP=$(cd "$HERE/.." && pwd)
BUILD="$HERE/build"
BIN="$BUILD/fmp_tests_asan"
TMPROOT=$(mktemp -d "${TMPDIR:-/tmp}/fmp-test.XXXXXX")
cleanup() { rm -rf "$TMPROOT"; }
trap cleanup EXIT INT TERM

CC=${CC:-cc}
CFLAGS="-std=gnu11 -DFMP_HOST_TEST -I$HERE/shim -I$APP/src -I$HERE -Wall -Wextra -Wno-unused-parameter -g -fsanitize=address,undefined -fno-omit-frame-pointer"

mkdir -p "$BUILD"
echo "== compiling host harness =="
# shellcheck disable=SC2086
"$CC" $CFLAGS -o "$BIN" \
    "$APP/src/fmp_util.c" "$APP/src/fmp_scan.c" "$APP/src/fmp_ops.c" \
    "$APP/src/fmp_share.c" \
    "$APP/src/fmp_ui.c" "$APP/src/fmp_ui_flow.c" "$APP/src/file_manager.c" \
    "$HERE/fake_storage.c" "$HERE/fake_ui.c" "$HERE/fake_share_link.c" "$HERE/test_common.c" \
    "$HERE/test_main.c" "$HERE/test_util.c" "$HERE/test_scan.c" "$HERE/test_ops.c" \
    "$HERE/test_ui.c" "$HERE/test_robustness.c" "$HERE/test_share.c" "$HERE/test_audit.c"

echo "== running all suites (fake SD card in $TMPROOT) =="
FMP_TEST_ROOT="$TMPROOT/run" "$BIN"

if [ "${1:-}" != "--no-shots" ]; then
    echo "== capturing screens =="
    rm -rf "$APP/docs/screenshots_pbm" "$APP/docs/screenshots"
    mkdir -p "$APP/docs/screenshots_pbm"
    FMP_TEST_ROOT="$TMPROOT/shots" "$BIN" --screens "$APP/docs/screenshots_pbm" >/dev/null
    python3 "$HERE/pbm_to_png.py" "$APP/docs/screenshots_pbm" "$APP/docs/screenshots" 3
fi
echo "== done =="
