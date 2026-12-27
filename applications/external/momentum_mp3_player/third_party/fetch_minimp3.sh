#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
TARGET="${SCRIPT_DIR}/minimp3.h"
URL="https://raw.githubusercontent.com/lieff/minimp3/master/minimp3.h"

if [[ -f "${TARGET}" ]]; then
    echo "minimp3.h already exists at ${TARGET}"
    exit 0
fi

echo "Downloading official CC0 minimp3.h from lieff/minimp3..."
curl -fsSL "${URL}" -o "${TARGET}"
echo "Saved to ${TARGET} ($(wc -c < "${TARGET}") bytes)"
