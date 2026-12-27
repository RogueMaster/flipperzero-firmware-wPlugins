# SweetIR (Flipper Zero)

![SweetIR](screenshot.png)

A cute remote to control televisions with your Flipper Zero. Simple interface, intuitive controls, and no extra bloat.

## Features

- Loads straight into your last used remote
- Compatible with the built-in infrared app
- Includes both primary controls (Power, Mute, Volume, Channel) and navigation (Input, D-Pad, Back, Menu)
- Blinks with LED cutely

## Development

Pull requests and bug reports are highly encouraged! Feel free to open an issue or submit a PR if you run into any problems or want to contribute improvements.

### Docker Build

```bash
docker compose run --rm --build sweetir
```

### Native Build

```bash
ufbt update -b 1.4.3 # optional: set SDK version
ufbt                 # build
ufbt launch          # start
```

## License

This project is distributed under the GNU General Public License v3.0. See [LICENSE](LICENSE) for the full license text.

