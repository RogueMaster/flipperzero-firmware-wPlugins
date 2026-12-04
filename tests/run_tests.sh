#!/bin/sh
# Builds the furi-free core for this PC and runs its tests.
# Needs a host C compiler: py -m pip install ziglang
set -e
cd "$(dirname "$0")/.."
mkdir -p tests/build
py -m ziglang cc -std=c11 -Wall -Wextra -Werror -fsanitize=undefined \
    tests/test_core.c core/*.c -o tests/build/test_core.exe
tests/build/test_core.exe
