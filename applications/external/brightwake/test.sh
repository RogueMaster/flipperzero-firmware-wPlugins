#!/bin/sh
# Host tests with the sanitizers, one process a part, all at once. ./test.sh NAME runs one part.
# ./test.sh bench times the drawing instead (optimised, no sanitizers).
cd "$(dirname "$0")" && mkdir -p build || exit 1
SRC="test.c galaxy.c flight.c traffic.c screens.c view.c -lm"
if [ "$1" = bench ]; then
    cc -std=gnu11 -Os -I. $SRC -o build/bench && build/bench bench
    exit
fi
cc -std=gnu11 -O1 -g -Wall -Wextra -Wdouble-promotion -fsanitize=address,undefined -fno-sanitize-recover=all -I. \
    $SRC -o build/test || exit 1
[ -n "$1" ] && { build/test "$1"; exit; }
parts=$(build/test list) || exit 1
pids=""
for p in $parts; do
    build/test "$p" >"build/$p.log" 2>&1 &
    pids="$pids $!:$p"
done
bad=0
for q in $pids; do
    if wait "${q%%:*}"; then cat "build/${q#*:}.log"; else bad=1; echo "FAILED: ${q#*:}"; cat "build/${q#*:}.log"; fi
done
[ $bad = 0 ] && echo "all passed"
exit $bad
