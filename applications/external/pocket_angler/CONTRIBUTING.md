# Contributing to Pocket Angler

Bug reports, ideas and pull requests are welcome. If you are changing gameplay
or a screen, please check the conventions in [CLAUDE.md](CLAUDE.md) first -
the source layout (2 levels under `src/`), the pure-module boundary
(`src/main.c` is the only file that includes Flipper headers) and the 128x64
layout constants are what keep the device build and the host emulator in sync.

## Set up

```bash
python3 -m venv .venv && .venv/bin/pip install ufbt   # device build (ufbt)
sudo apt-get install -y make clang                    # host emulator
make build                                            # -> dist/pocket_angler.fap
```

`ufbt` is picked up from `.venv/bin/ufbt` first, then from `PATH`. The first
`make build` downloads the SDK and ARM toolchain into `~/.ufbt` (a few
minutes, once). `node >= 18` is needed only for `make dev` (the browser
emulator).

## Test before opening a pull request

```bash
make -s -C emu clean && make -s -C emu sim && make -s -C emu smoke
make -s -C emu barcheck
make build                  # must print INSTALL dist/pocket_angler.fap and APPCHK
```

`make smoke` should report 1525 ink pixels; `make build` should pass `APPCHK`
with `API: 88.2` and the compile database should list one entry per
`src/**/*.c` with nothing from `emu/` or `tools/`. The full list of host
harnesses under `tools/`, and the extra device-glue checks, are in the
"Tools & test harnesses" section of
[docs/design-notes.md](docs/design-notes.md).

Harnesses that write PBMs or other dumps should write them under a temp
directory (pass the path as an argument), not into the repository.

## Changes

- Keep `src/game/*.c` and `src/render/*.c` free of Flipper headers; they must
  keep compiling on the host with `-Wall -Wextra`.
- If you add a source file, remember `application.fam`'s globs are not
  recursive past `src/*/*.c*`.
- Add or update the host check that covers your change, and say in the pull
  request how you verified it.
- Save-file changes must bump `SAVE_VERSION` and keep reading the previous
  size (see the "Save data" section of
  [docs/design-notes.md](docs/design-notes.md)).
- Do not commit build output (`dist/`, `build/`, `emu/build/`, `*.fap`).

## License

By contributing you agree that your contributions are licensed under the
[MIT License](LICENSE).
