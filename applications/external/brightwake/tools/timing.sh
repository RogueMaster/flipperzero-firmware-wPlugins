#!/bin/sh
# Builds with the timers and the autopilot's tour, runs it on the Flipper, and prints 27 seconds of its log.
# tools/timing.sh [pictures a second] [soak]   soak: 50 seconds of fights and mining in lawless space instead
# Then leave the app (hold Back) and run ufbt launch to put the normal build back.
cd "$(dirname "$0")/.." || exit 1
X=; T=29; [ "$2" = soak ] && X=', "BW_SOAK"' && T=52
cp application.fam build/application.fam.keep
sed -i '' 's/^    requires=/    cdefines=["BW_DEBUG", "BW_AUTOSTART=1", "BW_FPS='${1:-30}'"'"$X"'],\n    requires=/' application.fam
ufbt launch; rc=$?
cp build/application.fam.keep application.fam
[ $rc = 0 ] || exit $rc
sleep 2
"$HOME/.ufbt/toolchain/arm64-darwin/bin/python3.11" tools/cli.py -t $T "log info"
