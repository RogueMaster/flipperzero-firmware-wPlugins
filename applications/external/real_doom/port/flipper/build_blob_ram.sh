#!/bin/bash
# Copyright (C) 2026 HedgDifuse
# SPDX-License-Identifier: GPL-2.0-or-later
# Build the engine image for the RAM build by hand:
# port/flipper/fap_ram/files/engine_ram.bin. The work is port/tools/build_engine_ram.py
# (which the app's manifest, application.fam at the repository's root, runs
# itself when ufbt builds the app); EXTRA_DEFS, EXTRA_CFLAGS and PIC pass through.
set -e
cd "$(dirname "$0")"
PY=$(command -v python3 || command -v python)
"$PY" ../tools/build_engine_ram.py "$@"
