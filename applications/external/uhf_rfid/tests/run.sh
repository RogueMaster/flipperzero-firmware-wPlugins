#!/bin/sh
# Builds the reader code for this computer and runs it against a simulated module.
# Needs only a C compiler. Run it before committing.
set -e
cd "$(dirname "$0")/.."
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
export SHIM_SD_CARD="$out"
${CC:-cc} -std=gnu11 -g -Wall -Wextra -Werror -Wno-unused-const-variable \
    -fsanitize=address,undefined -fno-sanitize-recover=all \
    $CFLAGS -Itests/shim tests/*.c \
    uhf_worker.c uhf_module.c uhf_buffer.c uhf_tag.c uhf_tag_list.c uhf_tag_chip.c \
    uhf_tag_chip_db.c uhf_tid.c uhf_editor.c uhf_device.c \
    -o "$out/test"
"$out/test"
