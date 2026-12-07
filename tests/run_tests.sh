#!/bin/sh
# Host unit tests (no Flipper needed): number encoding, key file parsing and the
# INC/DEC/WR planner (checked against the firmware's own access-bit function).
#
# Usage: FW=/path/to/flipperzero-firmware tests/run_tests.sh
set -e
cd "$(dirname "$0")"
APP=..
FW=${FW:-../../flipperzero-firmware}
FWSRC=$FW/lib/nfc/protocols/mf_classic/mf_classic.c
if [ ! -f "$FWSRC" ]; then
    echo "Firmware source not found at $FW. Set FW=/path/to/flipperzero-firmware." >&2
    exit 1
fi
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT

gcc -Wall -Wextra -fsanitize=undefined -o "$T/num" $APP/vbe_num.c test_vbe_num.c && "$T/num"
gcc -Wall -Wextra -o "$T/keys" $APP/vbe_keyparse.c test_vbe_keyparse.c && "$T/keys"
(echo '#include <nfc/protocols/mf_classic/mf_classic.h>'; \
 awk '/^bool mf_classic_is_allowed_access_data_block\(/{p=1} p{print} p&&/^}/{exit}' "$FWSRC") > "$T/fw.c"
gcc -Wall -Wextra -Istubs -include stubs/furi.h -o "$T/plan" $APP/vbe_plan.c test_vbe_plan.c "$T/fw.c" && "$T/plan"
