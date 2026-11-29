# Contributing to FlipperLog

First off, thank you for considering contributing to FlipperLog.

## Where do I go from here?

If you've noticed a bug or have a feature request, make one! It's generally best if you get confirmation of your bug or approval for your feature request via [GitHub Issues](https://github.com/KostaD02/FlipperLog/issues) before starting to code.

## Project structure

```
flipper-app/
├── application.fam         # App manifest: id, name, category, version, icon
├── flipperlog.png          # App icon, 10x10 and 1-bit as the Flipper Apps Catalog requires
├── README.md               # Description shown in the Flipper Apps Catalog
├── docs/CHANGELOG.md       # Changelog shown in the Flipper Apps Catalog, generated on release
├── screenshots/            # Screenshots for the Flipper Apps Catalog, 512x256 as the Flipper draws them
├── flipperlog.c            # Entry point: allocates the app, runs it, frees it
├── flipperlog.h            # App state, view ids and custom events
├── config.h                # Limits and paths shared by the modules
│
├── core/
│   ├── export.c            # Save log: writes the lines in memory to a file
│   ├── record.c            # Parser of the log format: one line in, type, uptime and payload out
│   ├── settings.c          # Table of settings with their options and defaults, load and save
│   ├── stats.c             # Counters and device state behind the side panel
│   ├── store.c             # Scrollback: the lines kept in memory
│   └── uart.c              # Serial port and the worker thread that splits bytes into lines
│
├── scenes/
│   ├── scene_config.h      # The list of scenes, one ADD_SCENE per screen
│   ├── scene.c             # Handler tables generated from scene_config.h
│   ├── scene_log.c         # Live log
│   ├── scene_menu.c        # Menu opened with OK
│   ├── scene_settings.c    # Settings list, built from the table in core/settings.c
│   ├── scene_save.c        # Saves the log and shows the result
│   └── scene_help.c        # Help text, update it when a setting or a button changes
│
└── views/
    └── view_log.c          # Drawing and input of the live log

src/
├── FlipperLog.h            # The Arduino library: the FlipperLog object and its public methods
└── flipperlog/
    ├── config.h            # Version, levels and the default of every option
    ├── board.h             # Board id from the macros the Arduino build defines
    ├── built_at.h          # Compile time as a flash string
    ├── free_ram.h          # Free RAM per architecture
    └── reset_reason.h      # Reset cause per architecture

examples/Simple/            # Button counter that sends every kind of line
library.properties          # Arduino library manifest
keywords.txt                # Syntax highlighting in the Arduino IDE

images/
├── logo.png                # Repository logo, the app icon enlarged
├── simple-wiring.svg       # Wiring of the Simple example on a breadboard
└── *.png                   # The screenshots of the README, with a margin around the screen

scripts/
├── ufbt.mjs                # Runs ufbt inside flipper-app, behind the package.json scripts
└── version.mjs             # Writes a new version into the library, the app and its changelog on release
```

The Arduino library sits at the repository root because the Arduino Library Manager expects `library.properties`, `src/` and `examples/` there.

The log format is documented in the [README](README.md#log-format).

## Setting up for local development

**Requirements:** Python 3, Node.js 18+, pnpm, a Flipper Zero on the official release firmware

```bash
# 1. Clone the repository
git clone https://github.com/KostaD02/FlipperLog.git
cd FlipperLog

# 2. Install the commit hooks
pnpm install

# 3. Install ufbt, the Flipper build tool (py instead of python3 on Windows)
python3 -m pip install --upgrade ufbt

# 4. Build the app, the first run downloads the SDK
pnpm build
```

To install the build on a connected Flipper and start it:

```bash
pnpm start
```

qFlipper and any other program holding the Flipper's serial port must be closed first.

The scripts in `package.json` are thin wrappers that run ufbt inside `flipper-app/`. The only packages `pnpm install` brings in are the commit hooks.

| Script              | Does                                           |
| ------------------- | ---------------------------------------------- |
| `pnpm start`        | Build, install on the Flipper and start the app |
| `pnpm build`        | Build `flipper-app/dist/flipperlog.fap`        |
| `pnpm format`       | Rewrite the sources with the SDK's clang-format rules |
| `pnpm format:check` | Report formatting problems without changing files |
| `pnpm clean`        | Remove the build output                        |
| `pnpm cli`          | Open the Flipper's command line                |
| `pnpm sdk:update`   | Download the latest SDK                        |

### VS Code

The workspace recommends the clangd extension and points it at the ARM compiler ufbt installs. Code completion works after the first build, which writes `flipper-app/.vscode/compile_commands.json`.

## Formatting

Run `pnpm format` before opening a pull request.

Comments are kept for what the code cannot say on its own, one short line in [Better Comments](https://marketplace.visualstudio.com/items?itemName=aaron-bond.better-comments) style: `// ?` for the reason behind something, `// *` for something important, `// !` for a warning, `// todo` for work left.

## Firmware compatibility

The same source is built for the official firmware and for Momentum, so only functions exported by both can be used. Before using a new SDK function, look it up in both tables:

- Official: [`targets/f7/api_symbols.csv`](https://github.com/flipperdevices/flipperzero-firmware/blob/dev/targets/f7/api_symbols.csv)
- Momentum: [`targets/f7/api_symbols.csv`](https://github.com/Next-Flip/Momentum-Firmware/blob/dev/targets/f7/api_symbols.csv)

A line starting with `Function,+,` is available to apps.

## Working on the Arduino library

The Arduino IDE only sees libraries inside its sketchbook. Link the repository there once, then open the examples from **File → Examples → FlipperLog**:

```bash
# Windows, from a terminal. The sketchbook path is shown in File → Preferences
mklink /J "%USERPROFILE%\Documents\Arduino\libraries\FlipperLog" "D:\path\to\FlipperLog"

# macOS and Linux
ln -s /path/to/FlipperLog ~/Arduino/libraries/FlipperLog
```

With `arduino-cli` no link is needed:

```bash
arduino-cli compile --fqbn arduino:avr:uno --library . --warnings all examples/Simple
```

Compile the example for the Uno, the Nano and the Pro Mini before opening a pull request, and keep the library free of warnings. The size the compiler prints is worth a look: the Uno has 2 KB of RAM.

The library is header-only on purpose. An option such as `FLIPPERLOG_LEVEL` is a `#define` in the sketch, and it only reaches code that is compiled together with the sketch.

## Trying it without the library

Any sketch that prints lines works. This one prints a line every second:

```cpp
void setup() {
  Serial.begin(115200);
}

void loop() {
  Serial.print("INFO ");
  Serial.print(millis());
  Serial.println(" hello from Arduino");
  delay(1000);
}
```

Wire it as described in the [README](README.md#wiring). On an Uno or Nano the TX pin is pin 1.

## Pull Requests

1. Create a new branch from `main` for your feature or bugfix.
2. Commit your changes. We use `commitlint` and `husky` to enforce [Conventional Commits](https://www.conventionalcommits.org/en/v1.0.0/). Please format your commit messages accordingly (e.g., `feat: add level filter`, `fix: keep scroll position on clear`). The same hook setup checks the formatting of the app before each commit.
3. Push to your fork and submit a Pull Request against the `main` branch.
4. Provide a clear and descriptive PR body detailing what the PR solves or implements.

---

Thanks again for your contribution!
