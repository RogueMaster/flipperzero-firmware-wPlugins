#!/bin/sh
# Builds the host tests with the sanitizers and runs their parts side by side. Prints each part's output.
cd "$(dirname "$0")" || exit 1
out=$(mktemp -d)
python3 tools/gen_tales.py || exit 1
cc -std=gnu11 -O1 -g -Wall -Wextra -fsanitize=address,undefined -fno-sanitize-recover=all -I. \
    test.c game.c world.c idle.c tale.c menu.c render.c -o "$out/lft" || exit 1
pids=
part() { # name, share, shares
    ("$out/lft" "$@" >"$out/$1$2.log" 2>&1; echo $? >"$out/$1$2.rc") &
}
part play; part idle
for i in 0 1 2; do part world $i 3; part delve $i 3; done
for i in 0 1; do part fuzz $i 2; done
wait
bad=0
for f in "$out"/*.log; do
    cat "$f"
    [ "$(cat "${f%.log}.rc")" = 0 ] || { echo "FAILED: $(basename "$f" .log)"; bad=1; }
done
rm -rf "$out"
[ $bad = 0 ] && echo "all passed"
exit $bad
