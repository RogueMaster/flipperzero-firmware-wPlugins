# Finscope app for Flipper Zero

The app sends captures to the page at [finscope.talaluev.me](https://finscope.talaluev.me). Install it from [Flipper Apps](https://lab.flipper.net/apps/finscope), or build it yourself:

```
ufbt update
ufbt
ufbt launch
```

## Protocol

One USB CDC port, taken from the CLI while the app runs. Integers are little endian. The host sends 8-byte frames.

| Request | Reply |
| --- | --- |
| `F L I 0 0 0 0 0` | `FLA1`, u8 version (2), u32 CPU Hz, u16 max records |
| `F L C mask dur_lo dur_hi max_lo max_hi` | `FLAD`, u32 n, u32 CPU Hz, u32 total cycles, then n records of u8 levels and u32 cycles |
| `F L A mask dur_lo dur_hi max_lo max_hi` | the `FLAD` block, then `FLAA`, u32 n, u32 sample period in CPU cycles, then n samples of u16 millivolts |

`mask` selects the channels whose edges are recorded, duration is in milliseconds up to 1000. Record 0 is the state at time 0, each next record is a change. Level bits 0 to 7 are PC0, PC1, PC3, PB2, PB3, PA4, PA6, PA7. Interrupts are off during a capture, so no edge is missed.

## Analog

`A` also samples PA7 (header pin 2) through the ADC: `furi_hal_adc_acquire`, `furi_hal_adc_configure_ex` (2.5 V scale, 64 MHz synchronous clock, no oversampling, 24.5 clock sampling time), `furi_hal_adc_read` on the channel that `gpio_pins` lists for PA7, `furi_hal_adc_convert_to_voltage`, `furi_hal_adc_release`. The pin is analog for the capture and an input again after it, so bit 7 of the mask is ignored.

Range 0 to 2.5 V. Period = max(CPU Hz / 20000, duration / 8192): 20 kHz up to 0.4 s, 8192 samples beyond. Samples are read in the same loop as the edges; during one conversion (about 37 ADC clocks plus register access, roughly 1 µs) the loop does not look at the pins, so an edge can be stamped that much late. Not yet measured on hardware. If the 16 KB sample buffer did not fit in memory, n is 0.

References: `applications/examples/example_adc` in the Flipper Zero firmware, and anfractuosity/flipperscope.
