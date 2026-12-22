# Gray levels on the Flipper Zero's 1-bit LCD

The Flipper Zero's screen is a 128x64 monochrome STN LCD driven by an ST7567
controller. Each pixel is either on or off. This document describes how this
project shows 11 stable gray levels on it, fast enough for a game, on the
stock firmware. The technique is not specific to Doom: any app that can draw
on the canvas can use it.

The description in this document is dedicated to the public domain (see the end).

## 1. Why a blinking pixel looks gray

STN liquid crystal is slow: a pixel needs tens of milliseconds to turn fully
dark or fully clear. If a pixel is switched on in some subframes and off in
others, faster than the crystal can follow, the eye (and the crystal itself)
averages it to a gray. A pixel that is dark in L of every P subframes shows
level L of P: 0 is white, P is black.

The trick is to make the blinking invisible: the subframes must reach the panel
at a steady rate, the dark pulses must be spread out, and neighbouring pixels
must not blink together.

## 2. Which levels, and which pixels blink together

A level is dark in k of every n subframes, n from 2 to 5: 0, 1/5, 1/4, 1/3, 2/5,
1/2, 3/5, 2/3, 3/4, 4/5 and 1, eleven in all. Short periods matter more than many
levels: the slowest blink is 15 Hz at n = 5, where 1 of 8 would have 9.4 Hz. The
dark subframes are spread evenly over the period.

Neighbouring pixels start their period at different phases, so a flat gray does
not pulse as a whole. Two things have to stay even in every single subframe
([gray_planes.h](../port/flipper/fap/gray_planes.h)):

- **The rows.** The eye follows what moves, and then sees the subframes apart.
  With phases from a 4x4 Bayer matrix a half gray is two dark rows, two light
  ones: a moving picture falls apart into horizontal bands.
- **The pixels a spatial dither picks.** If the phases come from the same matrix
  as the dither (section 6), all the pixels the dither gives one level share a
  phase, and a whole wall of some brightness blinks as one.

So halves are laid as bricks two pixels wide, quarters by a 4x4 table in which
every row, every column and every four successive ranks of the dither have all
four phases, thirds along diagonals and fifths by knight's moves. At worst the
number of dark pixels in a flat area differs by 6.3% of its pixels between
subframes ([test_planes.c](../port/graylab/test_planes.c)).

## 3. In step with the controller's scan

This is the part that makes it work or not.

The ST7567 shows its RAM line by line, 65 lines a frame, at the rate of its own
oscillator, typically 70-80 Hz. The rate cannot be set, and no signal tells
where the scan is. A picture sent at another rate drifts through the scan: some
lines show a subframe twice or never, which is seen as pulsing grays or a tear
line that rolls over the screen. Matching the rate alone only slows it down.

But the scan's place can be known. Leaving power save restarts the oscillator,
so the first line comes a fixed time after it. This is done once, when the
display starts (it blanks the screen for a moment). From then on the app
computes where the scan is from two calibrated numbers: the rate, in
thousandths of a hertz, and the time from the restart to the first line.

The controller's RAM is 8 pages of 8 rows. Each page is written when the scan is
half a screen away from it, so every line shows every subframe exactly once.
There are about 5.8 ms to spare either way
([gray_sync.c](../port/flipper/fap/gray_sync.c)):

- nothing has to happen at an exact moment, so the thread sleeps on a hardware
  timer and never spins;
- the bus is held for one page at a time (0.2 ms);
- a page that comes a few milliseconds late cannot be seen.

## 4. Sharing the bus with the SD card

On the Flipper the SD card and the LCD share one SPI bus. Because of the slack
above, an SD read of 512 bytes (about 1 ms) between two pages does no harm. In a
95-second game with constant SD reads no page came late enough to meet the scan.

## 5. Calibration

The oscillator and the liquid crystal differ from unit to unit, and with the
temperature. Four steps, saved in `lcd.conf`
([calib_sync.c](../port/flipper/fap/calib_sync.c)):

1. **Stop the stripe**: the scan's rate. A stripe stands still at the right one.
2. **Put it on the marks**: the time from the restart to the first line.
3. **Hide the box**: the pixels' time to darken and to lighten. A box of blinking
   pixels vanishes in its surroundings when the computed gray is the real one.
4. **The picture**: how light it should be, to taste.

A pixel darkens and lightens exponentially, each way with its own time (about 69
and 52 ms on the test unit). From these two times the app computes how dark each
of the 11 levels really looks: 1/2 is 0.43 there, not 0.5.

## 6. From image brightness to levels

An image brightness `lum` (0 = black, 63 = white) becomes a darkness, by the
gamma of step 4, and then a place between the two levels whose computed darkness
is around it ([gray_tone.c](../port/flipper/fap/gray_tone.c)). It is kept as
level * 16 + fraction, and the fraction is spread over space
([fz_graymap.h](../port/platform/fz_graymap.h)):

    level = v / 16 + (v % 16 > bayer4[y % 4][x % 4])

so gradients run smoothly between the real levels.

## 7. Making a small game picture readable

At 128x64 with a few grays, a 3D view turns to mush unless the renderer helps.
The engine marks every pixel with what it drew there (wall, floor/ceiling,
sprite), and [fz_dither.c](../port/platform/fz_dither.c) treats each class
differently:

- **Walls and floors**: the calibrated tone above; floors a little lighter.
- **Geometry edges**: where a wall meets a floor, a ceiling or the sky, the
  pixel is drawn black. The room's shape stays visible even when the tones
  are close.
- **Sprites** (monsters, items, the weapon): local contrast is boosted (the
  difference from the 3x3 neighbourhood mean, times 2.2), the sprite's outermost
  pixels are black, and a one-pixel white halo separates it from the background.

Error diffusion (Floyd-Steinberg) was tried and rejected: it changes about 45%
of the pixels from one frame to the next, which looks like boiling noise on a
moving picture. The ordered dither stays put.

## 8. Doing it fast enough

The canvas buffer has the LCD's page layout (8-row pages of 128 bytes), and the
subframe is written straight into it. Four columns by eight rows are one 32-bit
word there. The 32 pixels' levels, 4 bits each, are turned into four such words,
one for each bit of the level; a few AND, OR and shift instructions then choose
among the 16 levels' patterns for all 32 pixels at once.

The conversion of the engine's picture (section 7) works on four pixels at a
time in the same way and takes 3.5 to 4.5 ms a game frame on the device.

## 9. Limits

- **Every screen is different.** The best rate, number of levels and gamma vary
  from unit to unit, which is why there is a calibration. The same image can
  look lighter, darker or more contrasted on another Flipper.
- **Screenshots lie.** qFlipper and other screen captures grab single
  subframes, so they show noise instead of grays. To show what the eye sees,
  average the subframes, as [lcdvideo.py](../port/tools/lcdvideo.py) does for
  the simulator.
- **The clock is not locked.** The place of the scan is computed, not measured,
  so an error in the rate adds up, and the temperature moves the oscillator. If a
  tear line comes into view, calibrate the first step again.
- **What does not work on the ST7567** (tested on the device): it cannot be read
  over its serial interface; display on (0xAF) and start line (0x40) do not
  restart the scan; display off and on (0xAE 0xAF) every subframe streaks the
  columns. Its variant ST7567A can run at 110-300 Hz, but the test unit has a
  plain ST7567.

## Public domain dedication

To the extent possible under law, the authors of this document have waived all
copyright and related rights to it and to the technique it describes, under the
[CC0 1.0 Universal](https://creativecommons.org/publicdomain/zero/1.0/)
dedication. Use it, implement it, change it, in any project, commercial or not,
with or without credit.

This covers this document only. The source code in this repository remains under
its own license (GPL-2.0, see [LICENSE](../LICENSE)); anyone can write their own
implementation from this description without being bound by it.
