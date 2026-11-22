#!/bin/sh
set -eu

SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
SRC_DIR="$SCRIPT_DIR/../src"
OUT="$SCRIPT_DIR/test_game"

COMPILER=${CC:-}
if [ -z "$COMPILER" ]; then
    for candidate in cc gcc clang; do
        if command -v "$candidate" >/dev/null 2>&1; then
            COMPILER=$candidate
            break
        fi
    done
fi

if [ -z "$COMPILER" ]; then
    echo "No host C compiler found; set CC to gcc or clang." >&2
    exit 1
fi

"$COMPILER" -std=gnu2x -Wall -Wextra -Werror -I"$SRC_DIR" \
    "$SRC_DIR/high_scores.c" \
    "$SRC_DIR/screen_gameplay_game.c" \
    "$SRC_DIR/screen_gameplay_game_fx.c" \
    "$SRC_DIR/screen_gameplay_game_map.c" \
    "$SRC_DIR/screen_gameplay_game_path.c" \
    "$SRC_DIR/screen_gameplay_game_spawn.c" \
    "$SRC_DIR/screen_gameplay_game_turn.c" \
    "$SCRIPT_DIR/test_game.c" \
    -o "$OUT"

"$OUT"
