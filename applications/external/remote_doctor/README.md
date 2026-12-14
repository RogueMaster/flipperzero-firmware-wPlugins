# Remote Doctor

Tells whether an infrared remote is still healthy. Point the remote at your Flipper Zero, run a test, and get a short verdict: Healthy, Check battery, Faulty button or Not enough data.

Remote Doctor only listens. It never transmits, and it saves nothing to the SD card.

## Tests

Button test: press each button of the remote once. The screen lists every distinct code it heard, with a press count. Decoded codes show protocol, address and command in hex. Signals no protocol matches show their shape instead, for example "112 bits, distance". A press that cannot be read at all is counted as garbled and flagged.

Hold test: hold one button for 3 seconds. Remote Doctor counts the frames and repeats it heard, how many could not be decoded, the gap between repeats against the protocol's nominal period, and how far the header timing is from nominal.

Verdict: press OK on either test. One line sums it up, and up to four short reasons follow, such as "2 of 8 presses garbled", "Timing 5% slow" or "Repeats stop at 1.6 s".

Demo remote: runs both tests on built-in, made-up signals: one healthy remote and one worn remote with a broken button and a slow clock. No real remote is needed to see how it works.

## What the verdict can and cannot tell

The Flipper's IR receiver only reports light or no light. It cannot measure how strong a remote's LED is, so the verdict is an informed hint, not a measurement.

- Some buttons garbled while others read clean points at worn contacts under those buttons.
- Most presses garbled, garbled frames during a hold, timing that drifts more than 4 percent, or repeats that stop early often mean a weak battery.
- Repeats also stop when the button is let go too soon, so hold it for the full 3 seconds.
- Testing from 1 to 2 meters away helps: a weak remote fails first with distance.

## Supported protocols

Any protocol the Flipper firmware decodes is listed by name. Timing and repeat gap checks use nominal values for NEC, NECext, NEC42, Samsung32, SIRC (12, 15 and 20 bit), RC5, RC5X, RC6, RCA, Pioneer and Kaseikyo. Signals no protocol matches, such as air conditioner remotes, are still counted by their shape.

## Controls

- Up and Down scroll a list.
- OK opens the verdict from either test.
- Back returns to the previous screen.

## License

MIT. See LICENSE.
