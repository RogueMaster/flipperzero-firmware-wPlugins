#!/bin/sh
# Build and run the host tests of the hardware independent code.
set -e
cd "$(dirname "$0")"
mkdir -p build
"${CC:-cc}" -std=gnu11 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
    -fno-sanitize-recover=all -I.. test_reader.c \
    ../reader/ndef.c ../reader/type_2_tag.c ../reader/type_4_tag.c ../reader/find_my_url.c \
    -o build/test_reader
./build/test_reader
