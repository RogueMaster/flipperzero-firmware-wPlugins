#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
build=$(mktemp -d "${TMPDIR:-/tmp}/underclock.XXXXXXXX")
trap 'rm -f "$build/combat" "$build/rooms"; rmdir "$build"' EXIT
for suite in combat rooms; do
    "${CC:-cc}" -O2 -std=c11 -Wall -Wextra -Werror "tests/$suite.c" \
        game.c floor.c progression.c -o "$build/$suite"
done
"$build/combat"
echo "Combat and replay checks passed."
"$build/rooms" "${1:-64}"
