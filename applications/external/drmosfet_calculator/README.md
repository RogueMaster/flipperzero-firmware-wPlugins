# Dr.MOSFET Calculator

A pocket calculator for Flipper Zero, built for electronics work and everyday mathematics.

![Calculator](screenshots/calculator-25.png)

Install from [Flipper Lab](https://lab.flipper.net/apps/drmosfet_calculator) (catalog may lag the source version).

## Features

- Scientific expressions with parentheses, powers, roots, trigonometry and factorials.
- Quadratic equations, Cardano (x^3 + px + q = 0), cube roots of signed numbers, and least common multiples.
- Cardano shows Delta, A, B and the real root when Delta > 0; repeated or three real roots otherwise.
- 28 electronics formulas: Ohm's law, power, LED resistors, dividers, RC, LC, PWM and more.
- Physics and waves: sound Doppler (moving source, stationary listener), one-way radio Doppler shift, free-space wavelength, ideal quarter-/half-wave antennas and dry-air sound speed.
- Selectable input units; resistor and capacitor marking decoder.
- 64-bit decimal, hexadecimal and binary conversion.
- English and Polish menu options.

## Controls

Use the directional pad to select keys and OK to enter a digit or operation.
Hold OK to evaluate the expression. Back deletes the last character; hold Back to exit.
MNU (Menu) or holding Up opens the tools menu. In forms, the step indicator shows the current field, = advances to the next field or displays the result, and UNIT changes the current field's unit. Back erases a character; with an empty field it returns to the preceding field in science, electronics and physics forms.

## Physics and waves

In the Doppler speed field, the +/- button switches between approach and recession. The chosen direction is shown on screen. Speed starts in km/h; switch to m/s with UNIT. Radio frequency and RF wavelength forms start in MHz. The output shows both received frequency (in the input unit) and signed shift in Hz. Use positive radial velocity for approach and negative for recession. The sound Doppler result is the received frequency, for a stationary listener and subsonic moving source. Sound speed is approximated by 331.3 + 0.606*T in m/s, for dry air between -50 and 60 C. The radio result is the signed frequency shift from the one-way longitudinal relativistic Doppler formula. Antenna lengths use ideal free-space wavelength and do not account for practical tuning or end effects. UNIT switches Hz/kHz/MHz or m/s/km/h. No radio transmissions or measurements are performed.

## Build and tests

Install [uFBT](https://github.com/flipperdevices/flipperzero-ufbt) and run ufbt from the repository root.
For the portable calculation tests:

    cc -std=c11 -Wall -Wextra -Werror -I. calc.c lab.c tests/test_calc.c -o calc_test
    ./calc_test

Host-side UI navigation test (mock canvas, both languages):

    cc -std=c11 -I. -Itests/ui_stubs calc.c lab.c tests/test_ui.c -o ui_test
    ./ui_test

This test drives the application navigation and keypad handlers and checks text placement using approximate font metrics. It is not a hardware display test.

The calculator uses ideal circuit models and is not a substitute for measurements or component ratings.

## License

MIT. See [LICENSE](LICENSE).

