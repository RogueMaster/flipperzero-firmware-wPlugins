# HyperFocus Calc (Flipper Zero)

External Flipper Zero app that computes **hyperfocal distance** from focal length (mm), aperture (full-stop sequence), and each sensor’s **circle of confusion** (CoC). CoC defaults to diagonal/1500 from sensor width and height (mm); you can override CoC manually in the sensor editor.

## Screenshots

**Main menu**

![Main menu](assets/menu.png)

**Hyperfocal calculator**

![Hyperfocal calculator screen](assets/hyperfocal.png)

Static images are stored in [`assets/`](assets/) (`menu.png`, `hyperfocal.png`).

## Calc screen

- **Up / Down**: focal length (1 mm steps, 8–600 mm).
- **Left / Right**: aperture in full stops: 1.4, 2, 2.8, 4, 5.6, 8, 11, 16, 22.
- **Back**: main menu.

## Sensor editor

- **W / H**: adjust with Left/Right in **0.01 mm** steps (two decimal places).
- **CoC**: adjust with Left/Right in **0.001 mm** steps (three decimal places). The line shows **d/1500** (reference from current W and H) next to your CoC value.
- Changing **W** or **H** recomputes CoC from **d/1500**; you can still edit CoC afterward.

## Compatibility

The `.fap` attached to each release is built for the official Flipper Zero firmware 1.5.1 (API 88.2). On other firmware versions or forks it may refuse to load; build it from source against your firmware instead.

## Development

```bash
make test      # Host unit tests (domain math)
make linter    # cppcheck on domain + tests
make format    # clang-format
make prepare   # Symlink into flipperzero-firmware/applications_user
make fap       # Build .fap (requires FLIPPER_FIRMWARE_PATH)
```

`make prepare` and `make fap` need your firmware path in a gitignored `local.mk`:

```makefile
FLIPPER_FIRMWARE_PATH = /path/to/flipperzero-firmware
```

## License

[GPLv3](LICENSE)
