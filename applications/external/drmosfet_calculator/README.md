# Dr.MOSFET Calculator

A pocket calculator for Flipper Zero, built for electronics work and everyday mathematics.

![Calculator](screenshots/calculator-29.png)

![Scrollable formula and legend](screenshots/study-scroll-29.png)
![Practical example](screenshots/study-example-scroll-29.png)

This repository contains the calculator source and build instructions. Build from the repository root with uFBT.

## Features

- Scientific expressions with parentheses, powers, roots, trigonometry and factorials.
- Huge numbers: exact factorial, permutations and combinations for n up to 200, grouped scrollable decimal digits with no floating-point rounding.
- Mathematics > Quadratic function: discriminant, real zeros, vertex, symmetry axis and value f(x), each with formula, legend and worked example.
- Cardano (x^3 + px + q = 0), cube roots of signed numbers, and least common multiples.
- Cardano shows Delta, A, B and the real root when Delta > 0; repeated or three real roots otherwise.
- 28 electronics formulas: Ohm's law, power, LED resistors, dividers, RC, LC, PWM and more.
- Special relativity: Lorentz factor, time dilation in both directions, length contraction and relativistic kinetic energy with a graphical radical, superscripts and selectable units.
- Physics and waves: sound Doppler (moving source, stationary listener), one-way radio Doppler shift, free-space wavelength, ideal quarter-/half-wave antennas and dry-air sound speed.
- Selectable input units; resistor and capacitor marking decoder.
- 64-bit decimal, hexadecimal and binary conversion.
- English and Polish menu options.

## Study menu

See [Study menu](docs/study-design.md) for the category tree, scrolling mathematical formulas and legends, practical examples and guided calculation.

## Quadratic function

![Quadratic function menu](screenshots/quadratic-menu-30.png)

![Vertex formula and fraction bars](screenshots/quadratic-vertex-formula-30.png)

Hold OK > Mathematics (Matematyka) > Quadratic function (Funkcja kwadratowa). Choose Delta, Real roots, Vertex, Axis of symmetry, or Function value f(x). Enter coefficients a, b, c (and x for f(x); only a and b for the axis). For a=0 the calculator reports that the function is not quadratic. Delta<0 has no real zeros; Delta=0 shows the double root only. The vertex reports p, q and minimum/maximum.

See [Mathematics roadmap](docs/math-roadmap.md) for future topics and measured RAM targets.

## Huge numbers

Mathematics > Huge numbers (Ogromne liczby). Exact factorial, ordered permutations and unordered combinations; n and k are whole literal decimal inputs 0..200 and k<=n. Exact result page shows digit count and grouped digits; Up/Down scroll a line, Left/Right a page. See [Huge numbers](docs/bigint-3.2.md).

## Controls

Use the directional pad to select keys and OK to enter a digit or operation.
Select = and press OK to evaluate the expression. Back deletes the last character; hold Back to exit.
Hold OK (or Up) to open the tools menu. The radical keys enter sqrt( and cbrt( in the expression. In forms, the step indicator shows the current field, = advances to the next field or displays the result, and UNIT changes the current field's unit. Back erases a character; with an empty field it returns to the preceding field in science, electronics and physics forms.

## Physics and waves

In the Doppler speed field, the +/- button switches between approach and recession. The chosen direction is shown on screen. Speed starts in km/h; switch to m/s with UNIT. Radio frequency and RF wavelength forms start in MHz. The output shows both received frequency (in the input unit) and signed shift in Hz. Use positive radial velocity for approach and negative for recession. The sound Doppler result is the received frequency, for a stationary listener and subsonic moving source. Sound speed is approximated by 331.3 + 0.606*T in m/s, for dry air between -50 and 60 C. The radio result is the signed frequency shift from the one-way longitudinal relativistic Doppler formula. Antenna lengths use ideal free-space wavelength and do not account for practical tuning or end effects. UNIT switches Hz/kHz/MHz or m/s/km/h. No radio transmissions or measurements are performed.

## Special relativity (Teoria wzglednosci)

![Lorentz factor formula](screenshots/relativity-gamma-formula-33.png)

Physics > Special relativity: enter speed as v/c (default), m/s or km/s. Calculate gamma, observer/proper time (s, min, h), contracted length (m), or relativistic kinetic energy (J). Speed must be nonnegative and strictly below c; the calculator uses the exact SI definition c = 299792458 m/s. Examples: v=0.8c gives gamma=5/3; 60 min proper time corresponds to 100 min in the observer frame; 10 m proper length contracts to 6 m. Inertial, uniform-motion model only; no acceleration or gravitational effects.

See [Special relativity](docs/relativity-3.3.md).

## Heat (Cieplo)
Hold OK, then select Heat (Cieplo). Select Aquarium/water temperature rise, kettle heating time, water heater power, room air temperature rise/time, building heat loss, energy, illustrative quick area estimate, custom area estimate, wall conduction, or net temperature change with effective thermal capacity. Time input defaults to minutes; UNIT switches seconds/minutes/hours. Values are heating-only, temperature **differences** in degrees Celsius/Kelvin. Results are ideal estimates, not thermostat settings or appliance instructions.
- Water: density approximately 1 kg/L; c = 4186 J/(kg K), liquid only. Delta T = P*t/(4186*L); t = 4186*L*Delta T/P; P = 4186*L*Delta T/t. Use effective heat delivered to water if known. No boiling, phase change, evaporation, tank loss or heat capacity of vessel included. Never use as an aquarium temperature limit or to run a kettle dry.
- Air only: rho=1.2 kg/m3, cp=1005 J/(kg K). Delta T=P*t/(1206*V). Room walls/furniture, ventilation and heat losses are omitted; not a prediction of actual room heating time.
- Building: H*Delta T in W (total heat loss H in W/K), or U*A*Delta T for one surface; no ventilation term unless included in H. Net heat model Delta T=P_net*t/3600/Ceff with Ceff in Wh/K and t in seconds; assumes constant net heat and thermal capacity.
- Quick 80 W/m2 is an **illustrative arithmetic assumption**, not a universal design value. Custom area form allows a known specific heat-load rate W/m2. Accurate heater sizing needs fabric and ventilation losses, design weather and local standards.
- Energy E=P*t/3600 Wh. Example: 1.5 kW for 10 minutes = 250 Wh.

## SD study assets (3.1+)

Full PL/EN study text is bundled in a single FAP asset extracted by the firmware at launch. Only the selected document's text is cached (two fixed 256-byte buffers), while formulas and calculations remain available even if the asset is missing or damaged. To update the study text, edit `study.h`/`study_uses.h` and run `python tools/generate_study_asset.py`. The `--check` option verifies that the committed `assets/study.bin` matches authoring text. The indexed little-endian format has bounds checks and a per-record checksum. See [asset format and tests](docs/study-assets-3.1.md).

## Build and tests

Install [uFBT](https://github.com/flipperdevices/flipperzero-ufbt) and run ufbt from the repository root.
For the portable calculation tests:

    cc -std=c11 -Wall -Wextra -Werror -I. calc.c lab.c tests/test_calc.c -o calc_test
    ./calc_test

Host-side UI navigation test (mock canvas, both languages):

    cc -std=c11 -I. -Itests/ui_stubs calc.c lab.c study_asset.c bigint.c tests/test_ui.c -o ui_test
    ./ui_test

This test drives the application navigation and keypad handlers and checks text placement using approximate font metrics. It is not a hardware display test.

The calculator uses ideal circuit models and is not a substitute for measurements or component ratings.

## License

MIT. See [LICENSE](LICENSE).


Exact integer regression:

    cc -std=c11 -I. bigint.c tests/test_bigint.c -o bigint_test
    python tools/test_bigint.py ./bigint_test


Relativity independent high-precision reference regression:

    cc -std=c11 -I. calc.c lab.c tests/test_relativity.c -lm -o relativity_test
    python tools/test_relativity.py ./relativity_test
