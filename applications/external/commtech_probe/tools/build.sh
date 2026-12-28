#!/bin/sh
# Copyright (c) 2026 banquii. SPDX-License-Identifier: GPL-3.0-only
# Builds the app with the SDK of Momentum mntm-012 (API 87.1), and refuses any other: an app built for
# another firmware may not start.
#
# Set up once (needs Python 3). The SDK gets a folder of its own, so another one in ~/.ufbt is left alone:
#   python3 -m venv ~/.ufbt-mntm012/venv
#   ~/.ufbt-mntm012/venv/bin/pip install ufbt
#   UFBT_HOME=~/.ufbt-mntm012 ~/.ufbt-mntm012/venv/bin/ufbt update \
#       --index-url=https://up.momentum-fw.dev/firmware/directory.json --channel=release
# This gets Momentum's latest release. If that is newer than mntm-012, this script says so and stops.
#
# Usage: sh tools/build.sh     (set UFBT_HOME first if the SDK is somewhere else)
set -eu
UFBT_HOME="${UFBT_HOME:-$HOME/.ufbt-mntm012}"
export UFBT_HOME
grep -q '"mntm-012"' "$UFBT_HOME/current/ufbt_state.json" 2>/dev/null || {
    echo "No Momentum mntm-012 SDK in $UFBT_HOME. See the top of this script." >&2
    exit 1
}
UFBT="$UFBT_HOME/venv/bin/ufbt"
[ -x "$UFBT" ] || UFBT=ufbt
cd "$(dirname "$0")/../app"
"$UFBT" build
echo "Built: $UFBT_HOME/build/commtech_probe.fap"
