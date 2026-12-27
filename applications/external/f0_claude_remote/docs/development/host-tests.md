---
description: How the core is tested on the Mac with no device, and what only the device can check.
---

# Host tests

```shell
mise run test
```

From `.mise/tasks/`:

- `test` builds the suites under `test/` with the system `cc` and runs them on the Mac,
  one `ok` line per test.

`mise run test` alone also needs the system `cc`, unpinned.
It compiles with the SDK's warning flags as errors,
plus the address and undefined-behavior sanitizers the device cannot run,
and needs no device.
A failed assertion stops the task non-zero, naming its file and line,
after the `ok` lines of the tests before it.

## Writing a test

The core, `src/core/`, includes no Flipper header, so it builds on the Mac.
A suite `test/<path>_test.c`, named for `src/core/<path>.c` at any depth,
is built with every `.c` under `src/core/` and every `*_fake.c` under `test/`:

- each test is a `static void test_…(void)` function on `assert`;
- `main` runs each through `test_run` from `test/test.h`, which prints `ok <name>`;
- code that sends keys gets a `Transport` from `transport_fake_alloc` in `test/transport_fake.h`,
  reads back each key down and up with `transport_fake_count` and `transport_fake_event`;
- code that reads a layout file gets a `LayoutSource` from `layout_source_fake_alloc` in `test/layout_source_fake.h`,
  which hands it the fields it is given, a line each;
- code that chooses among layout files gets a `LayoutFolder` from `layout_folder_fake_alloc` in `test/layout_folder_fake.h`,
  which lists the names it is given, hands the layout and the rejection given each,
  stops at a file read during a listing and at a listing left open,
  and reads back each file read with `layout_folder_fake_read_count` and `layout_folder_fake_read_name`;
- code that opens the options' choice gets an `OptionList` from `option_list_fake_short`, `option_list_fake_long` or `option_list_fake_layout` in `test/option_list_fake.h`.

A `.c` file under `test/` builds into no package, and lint checks it.

## What only the device checks

The platform layer, `src/platform/`, and the view, `src/ui/`, run only on the device:
the Bluetooth and USB links, the buttons, the screen, the options' file and the layout files on the SD card, the buzz and the flash, the dolphin's XP,
and what the keys do in Claude Code.
