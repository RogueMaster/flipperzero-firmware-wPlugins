# Deal With It

> The perfect comeback for your haters: certified random, hand-delivered in sunglasses.

A Flipper Zero app that builds a random, harmless insult out of pixel noise. An entropy bar
fills with real events from a sensor of your choice. Each third of the bar picks one piece of
the insult, and that piece appears out of flickering noise. Deal with it.

![Deal With It on Flipper Zero: the finished insult "You magnificent dolt with RAM full of memes" with pixel sunglasses on top and "again" in the corner](screenshots/result.png)

![Generation in progress: the first piece is fixed, the rest is still flickering pixel noise above the entropy bar](screenshots/generating.png)

The insults are meant to be cheeky, never hurtful: nothing about looks, origin, gender,
orientation, disability or religion, and no swearing. English and Spanish are included.

## Entropy sources

Pick the source in **Settings**. The bar only moves on real events: with no signal it waits.

| Source | What moves the bar |
| --- | --- |
| **Software** | Short presses of **OK** (holding it does not count) |
| **IR** | Signals from any infrared remote pointed at the Flipper |
| **Sub-GHz** | Signals on 433.92 MHz that rise clearly above the background noise, such as a key fob |

Every event is mixed into the pool together with the chip's hardware RNG. The app only
receives: it never transmits on Sub-GHz or infrared, and it releases the radio when you leave.

## Controls

| Input | Action |
| --- | --- |
| **OK** | Select in menus; in Software mode, feed the bar |
| **Right** | When the insult is complete, generate another |
| **Back** | Return to the menu |

## Insults

The pieces live in `assets/en.txt` and `assets/es.txt`, installed with the app under
`apps_assets/flipper_deal_with_it/` on the SD card. Each file has three sections of at least
40 pieces. If a file is missing or malformed, the app shows what is wrong and on which line.

## Compatibility

The `.fap` attached to each release is built for the official Flipper Zero firmware 1.5.1 (API 88.2). On other firmware versions or forks it may refuse to load; build it from source against your firmware instead.

## Build

Requires a local [flipperzero-firmware](https://github.com/flipperdevices/flipperzero-firmware)
tree, or [ufbt](https://github.com/flipperdevices/flipperzero-ufbt):

```bash
ufbt
ufbt launch
```

## Tests, format, lint

```bash
make test
make format
make linter
```

## Credits

The insult text uses `u8g2_font_6x10_tf` from [u8g2](https://github.com/olikraus/u8g2)
(BSD-2-Clause); its glyphs come from the X11 misc-fixed 6x10 font, which is public domain.

## License

[GPLv3](LICENSE)
