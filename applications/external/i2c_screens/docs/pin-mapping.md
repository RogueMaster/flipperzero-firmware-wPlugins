# Backpack pin mapping

This is an advanced setting for HD44780 displays connected through a PCF8574/PCF8574A or MCP23008 I2C expander. It is not a Flipper Zero GPIO pin remapper.

## External wiring (fixed)

| Display header | Flipper Zero |
| --- | --- |
| GND | GND (pin 18) |
| VCC | 3.3 V (pin 9), for 3.3 V-compatible modules |
| SCL | C0 (pin 16) |
| SDA | C1 (pin 15) |

Use 3.3 V logic and a suitable supply. If a module requires 5 V and has pull-ups to 5 V, use an appropriate bidirectional I2C level shifter. Power off before rewiring.

## What the setting changes

Flipper sends I2C bytes to an expander. The expander's eight outputs then drive the parallel LCD interface and backlight control circuit. Backpack mapping selects which bit of those bytes controls each internal signal.

| Signal | Purpose | PCF8574 default | MCP23008 default |
| --- | --- | --- | --- |
| RS | Instruction/data register select | P0 | GP1 |
| RW | Read/write selection (held low during writes) | P1 | GP0 |
| EN | LCD enable strobe | P2 | GP2 |
| BL | Backlight circuit control | P3 | GP7 |
| D4 | Data bit 4 | P4 | GP3 |
| D5 | Data bit 5 | P5 | GP4 |
| D6 | Data bit 6 | P6 | GP5 |
| D7 | Data bit 7 | P7 | GP6 |

These are the defaults implemented in screen.c, not a guarantee of any manufacturer's wiring. The MCP23008 profile remains experimental. Both defaults use active-high backlight control.

## Configure a known non-standard backpack

1. Disconnect the display session in the app before editing its profile.
2. Select the matching expander in Display setup.
3. Open Pin mapping. Use Up/Down to select a signal and Left/Right to swap its assigned output with another. Each output is assigned only once.
4. Set BL active HIGH or LOW to match the backlight circuit.
5. Use Factory mapping to restore that driver's defaults.
6. Return to the main menu, confirm the profile and reconnect.

Do not randomly change the mapping on unidentified hardware; a successful ACK is not evidence that the parallel LCD wiring is correct. The app writes to the selected device and does not automatically identify or probe its internal wiring. This menu is not used by native I2C OLED or ST7032 profiles. RW mapping does not enable DDRAM/CGRAM readback.

## Troubleshooting

- No I2C ACK: check power, GND, SDA/SCL, pull-ups, address and voltage compatibility first.
- ACK but blank LCD: check controller, display size, supply voltage, physical contrast potentiometer and known backpack mapping.
- Garbled text: verify D4-D7 order, RS and EN assignments and display geometry.
- Backlight inverted: check polarity against the actual transistor or driver circuit.
- Still uncertain: consult the module schematic or datasheet rather than testing arbitrary assignments.

The normal PCF8574 LCD1602 at 0x27 uses the default profile; no mapping changes are usually necessary.
