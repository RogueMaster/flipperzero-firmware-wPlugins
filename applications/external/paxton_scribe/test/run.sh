#!/bin/sh
# The tests on a PC. CC = any gcc.
cd "$(dirname "$0")/.." || exit 1
OUT=$(mktemp -d)
mkdir -p test/ext
trap 'rm -rf "$OUT" test/ext' EXIT
FLAGS="-std=gnu11 -O1 -Wall -Wextra -Wno-format -Itest/stub"
FAILED=0
test_one() {
    NAME=$1
    shift
    ${CC:-gcc} $FLAGS "test/$NAME.c" "$@" -o "$OUT/$NAME" && "$OUT/$NAME" || FAILED=1
}
test_one test_read hitag2_script.c hitag2_session.c hitag2_decode.c paxton_fob.c
# The DMA takes 32-bit addresses, which a PC does not have
test_one test_reader hitag2_script.c hitag2_session.c hitag2_decode.c paxton_fob.c \
    -Itest/stub/reader -Wno-pointer-to-int-cast
test_one test_fob paxton_fob.c
test_one test_file paxton_file.c paxton_fob.c
[ $FAILED = 0 ] && echo "All tests passed"
exit $FAILED
