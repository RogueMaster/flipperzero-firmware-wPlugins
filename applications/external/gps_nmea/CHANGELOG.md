# Changelog

## 1.6

- Main screen redrawn with [Ink](https://github.com/DarkFlippers/flipper-ink): the speed is the big number, with one decimal. Altitude and course are whole numbers, and long values no longer overlap
- The app says when nothing arrives from the module, when the baud rate looks wrong, and when there is no position yet, instead of showing zeros or `nan`
- **OK** opens the settings: speed unit, baud rate, backlight and deep sleep. The backlight moved from a press of OK to holding it. The other held buttons work as before
- **Right** tries the next baud rate when the data can't be read
- Fixed: at a wrong baud rate the app could stop receiving until the rate was changed
