#!/bin/sh
#
# Build the Celebrity app and put it — together with its people database — on
# the Flipper, then launch it.
#
# Two builders, chosen by $BUILDER:
#
#   fbt (default)  A firmware checkout's own build system, found at $FBT_ROOT
#                  (default: ../momentum-firmware). It targets the firmware that
#                  checkout is, which is the firmware on your Flipper — the
#                  reason it is the default. The checkout reaches this app
#                  through one symlink at applications_user/celebrity.
#
#   ufbt           The standalone single-app builder, for building against some
#                  other firmware. Point it at whatever you want to target:
#
#                      pipx install ufbt
#                      ufbt update --index-url=https://up.momentum-fw.dev/firmware/directory.json --channel=release
#                      BUILDER=ufbt ./deploy.sh
#
#                  Without an index URL it builds against official firmware.
#
# Why the choice matters: a .fap records the API version it was built against,
# and the loader refuses one newer than the running firmware (see
# flipper_application.c, is_too_new). Official firmware is API 88.2 and the
# Momentum checkout here is API 87.1, so an official-firmware build will not run
# on a Momentum device. Build for the firmware you are running.
#
# What goes where:
#
#   celebrity.fap    -> /ext/apps/Games/celebrity.fap
#   data/celebrities.csv -> /ext/apps_data/celebrity/celebrities.csv
#
# The database is deliberately not inside the .fap: it is end-user data, edited
# on the card and replaced without rebuilding.

set -eu

ROOT="$(cd "$(dirname "$0")" && pwd -P)"
FBT_ROOT="${FBT_ROOT:-$ROOT/../momentum-firmware}"
CSV="$ROOT/data/celebrities.csv"

if [ "${BUILDER:-fbt}" = "ufbt" ]; then
    if ! command -v ufbt >/dev/null 2>&1; then
        echo "BUILDER=ufbt, but there is no ufbt on PATH." >&2
        echo "Install it with: pipx install ufbt" >&2
        exit 1
    fi
    echo "Building with ufbt, against whichever firmware it is pointed at"
    (cd "$ROOT" && ufbt)
    FAP="$ROOT/dist/celebrity.fap"
else
    if [ ! -d "$FBT_ROOT" ]; then
        echo "No firmware checkout at $FBT_ROOT." >&2
        echo "Set FBT_ROOT=<firmware dir>, or build with ufbt: BUILDER=ufbt ./deploy.sh" >&2
        exit 1
    fi
    echo "Building with fbt in $FBT_ROOT"
    (cd "$FBT_ROOT" && ./fbt fap_celebrity)
    FAP="$FBT_ROOT/build/f7-firmware-C/.extapps/celebrity.fap"
fi

if [ ! -f "$FAP" ]; then
    echo "Expected a .fap at $FAP, but there is none." >&2
    exit 1
fi

# Sending files to the device needs the storage helper that ships with a
# firmware checkout — ufbt only builds. Without one, install by hand.
if [ ! -f "$FBT_ROOT/scripts/runfap.py" ]; then
    echo "Built $FAP" >&2
    echo "No firmware checkout at $FBT_ROOT, so nothing was sent to the device." >&2
    echo "Copy it to /ext/apps/Games/ with qFlipper, and $CSV" >&2
    echo "to /ext/apps_data/celebrity/." >&2
    exit 0
fi

# fbt prepends its own toolchain to PATH; the system python3 has no pyserial.
PYTHON="$FBT_ROOT/toolchain/x86_64-linux/bin/python3"
[ -x "$PYTHON" ] || PYTHON=python3

# The .fap goes first: the helper closes whatever is running and launches the
# first target, so the database must be listed after it.
exec "$PYTHON" "$FBT_ROOT/scripts/runfap.py" -p auto \
    -s "$FAP" "$CSV" \
    -t /ext/apps/Games/celebrity.fap /ext/apps_data/celebrity/celebrities.csv
