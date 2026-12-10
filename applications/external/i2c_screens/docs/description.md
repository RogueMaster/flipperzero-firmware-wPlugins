# I2C Screens

Scan, test and control I2C LCD and OLED displays using Flipper Zero.

## Features

- I2C address scanner and selectable display profiles
- Text, pixel, checkerboard, line and character tests
- Display power, backlight, cursor, contrast and inversion controls where supported
- I2C communication diagnostics with success and error counters
- Custom text and 5x8 glyph editor
- Restore the idle display state on exit

## Supported controllers

HD44780 with PCF8574 or MCP23008 backpacks, ST7032, SSD1306 and SH1106. Some driver profiles are experimental.

Connect SDA to C1 and SCL to C0. Use 3.3 V I2C signals and a suitable power supply. Select the actual controller before connecting. An ACK indicates bus communication, not that every pixel works.
