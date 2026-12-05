#!/bin/sh
set -eu

cd "$(dirname "$0")/.."
test_dir=$(mktemp -d)
trap 'rm -rf "$test_dir"' EXIT
sdk="$test_dir/sdk"
mkdir -p "$sdk/gui" "$sdk/input" "$sdk/storage" "$sdk/subghz/devices/cc1101_int" "$test_dir/sd"
for header in furi.h furi_hal.h gui/canvas.h gui/gui.h gui/view_port.h input/input.h storage/storage.h \
    subghz/devices/devices.h subghz/devices/cc1101_int/cc1101_int_interconnect.h; do
    touch "$sdk/$header"
done

compiler=${CC:-cc}
"$compiler" -std=c11 -Wall -Wextra -Werror -I . boar_calc.c tests/boar_calc_test.c -lm -o "$test_dir/calc"
"$compiler" -std=c11 -Wall -Wextra -Werror -I "$sdk" tests/boar_air_test.c -o "$test_dir/air"
"$compiler" -std=c11 -Wall -Wextra -Werror -I "$sdk" tests/boar_gpio_test.c -o "$test_dir/gpio"

"$compiler" -std=c11 -Wall -Wextra -Werror -I "$sdk" tests/boar_tabs_test.c -o "$test_dir/tabs"

"$compiler" -std=c11 -Wall -Wextra -Werror -I "$sdk" boar_calc.c tests/wildboar_lab_test.c -lm -o "$test_dir/lab"

cd "$test_dir/sd"
"$test_dir/calc"
"$test_dir/air"
"$test_dir/gpio"
"$test_dir/tabs"

"$test_dir/lab"
