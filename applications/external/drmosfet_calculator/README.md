# Dr.MOSFET Calculator

A pocket calculator for Flipper Zero, built for electronics work and everyday mathematics.

![Calculator](screenshots/calculator.png)

## Features

- Scientific expressions with parentheses, powers, roots, trigonometry and factorials.
- Quadratic equations and least common multiples.
- 28 electronics formulas: Ohm's law, power, LED resistors, dividers, RC, LC, PWM and more.
- Selectable input units; resistor and capacitor marking decoder.
- 64-bit decimal, hexadecimal and binary conversion.
- English and Polish menu options.

## Controls

Use the directional pad to select keys and OK to enter a digit or operation.
Hold OK to evaluate the expression. Back deletes the last character; hold Back to exit.
F or holding Up opens the tools menu. In the electronics forms, UNIT changes the current field's unit.

## Build and tests

Install [uFBT](https://github.com/flipperdevices/flipperzero-ufbt) and run ufbt from the repository root.
For the portable calculation tests:

    cc -std=c11 -Wall -Wextra -Werror -I. calc.c lab.c tests/test_calc.c -o calc_test
    ./calc_test

The calculator uses ideal circuit models and is not a substitute for measurements or component ratings.

## License

MIT. See [LICENSE](LICENSE).
