# Pot Tester

A Flipper Zero application by Enlighten Tech for testing passive potentiometers, estimating resistance and taper, and detecting irregular electrical response. No additional test circuit is required for supported potentiometers.

![Pot Tester live position and voltage display](screenshots/LiveTest.png)

## Getting started

Connect an isolated, unpowered potentiometer to the following GPIO pins:

| Flipper pin | GPIO | Potentiometer terminal |
| :---: | --- | --- |
| 6 | PB2 | Outer / VCC |
| 7 | PC3 | Wiper / D1 (if analogue) |
| 8 | GND | Outer / GND |

**Do not apply external voltage.** PB2 provides weak pull-up excitation, not a power supply. Verify the terminal markings before connecting; powered modules and digital-output devices are not supported.

Double-press OK from the main menu to open the built-in connection guide. Use Left and Right to navigate Help.

| Main menu | Connection guide |
| --- | --- |
| ![Main menu](screenshots/MainMenu.png) | ![GPIO connection guide](screenshots/Help.png) |

## Test modes

| Mode | Function |
| --- | --- |
| **Live Test** | Capture both end stops and view electrical position, equivalent voltage and raw ADC readings. Hold OK to recalibrate. |
| **Sweep Analysis** | Perform three guided sweeps to detect irregularities. View a condition summary, individual sweep details and suspect regions. Rotate steadily over 3-5 seconds per sweep. |
| **Identify Pot** | Capture both end stops and the mechanical midpoint to estimate resistance and suggest taper type. |
| **Calibration** | Use a known reference resistor to improve resistance estimates. Calibration is saved to the SD card. |

| Sweep Analysis | Identify Pot |
| --- | --- |
| ![Sweep Analysis results](screenshots/SweepAnalysis.png) | ![Resistance and taper identification](screenshots/IdentifyPot.png) |

The backlight stays active during button use or significant potentiometer movement and returns to automatic control after 60 seconds of inactivity.

## Instrument calibration

For improved resistance estimates, disconnect the potentiometer and connect a known 4.7, 10, 22 or 47 kΩ resistor between pins 6+7 (joined) and pin 8. Select the matching resistance in Calibration and capture a stable reading.

![Instrument calibration](screenshots/Calibration.png)

## Measurement notes

- PB2 uses its internal pull-up resistor; PC3 measures the wiper using the 2.5 V ADC scale.
- **V EQ** is the calibrated electrical position expressed as an equivalent 0-3.3 V output, not the actual measured voltage.
- Very low resistance may provide insufficient ADC resolution; high resistance may cause saturation.
- Resistance and taper results are estimates. Sweep results indicate suspicious electrical behaviour, not a definitive diagnosis or guarantee of condition.

## Build from source

With [uFBT](https://github.com/flipperdevices/flipperzero-ufbt) installed, run from the repository root:

```sh
ufbt
ufbt launch
```

## Licence

[MIT](LICENSE) - Copyright © 2026 Enlighten Tech.

Uses the [Enlighten Tech Flipper Zero UI library](https://github.com/gbhobbytech/enlighten-ui/tree/master/flipper-zero). See [ENTECH_UI_LICENSE](ENTECH_UI_LICENSE).
