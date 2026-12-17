#!/bin/sh
# Compare the trimmed load path with a full card image, over vmu_pack/.
#
#   tools/check.sh          # frame hash, all games
#   tools/check.sh asan     # every game under AddressSanitizer
#
# Needs a PSP2DC clone (just upstream) for scripts/dev/card-add-game.py.
set -e
cd "$(dirname "$0")/.."

UPSTREAM=scratch/upstream
[ -d "$UPSTREAM/scripts/dev" ] || { echo "run 'just upstream' first" >&2; exit 1; }
mkdir -p build/check

case "${1:-trim}" in
asan)
    cc -g -O0 -fsanitize=address -I src -o build/check/frame_asan tools/frame.c src/vmu_core.c
    fail=0
    for v in vmu_pack/*.vms; do
        build/check/frame_asan "$v" 5 >/dev/null 2>&1 || { fail=$((fail + 1)); echo "FAIL $v"; }
    done
    echo "asan failures: $fail / $(ls vmu_pack/*.vms | wc -l)"
    ;;
*)
    cc -O2 -I src -o build/check/frame tools/frame.c src/vmu_core.c
    python3 tools/mkcard.py build/check/empty.bin
    same=0
    diff=0
    for v in vmu_pack/*.vms; do
        python3 "$UPSTREAM/scripts/dev/card-add-game.py" \
            build/check/empty.bin "$v" build/check/one.bin G >/dev/null 2>&1 || continue
        a=$(build/check/frame "$v" 8)
        b=$(build/check/frame build/check/one.bin 8 full)
        if [ "$a" = "$b" ]; then
            same=$((same + 1))
        else
            diff=$((diff + 1))
            echo "DIFF $(basename "$v"): trimmed [$a] full [$b]"
        fi
    done
    echo "trimmed == full card image: $same / $((same + diff))"
    ;;
esac
