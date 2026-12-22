# Third-party notices

Original project code is licensed under Apache-2.0. Upstream-derived test data,
the Flipper firmware and SDK retain their own licenses.

## Flipper firmware and SDK

The build targets official Flipper firmware 1.5.1. The firmware repository's
[license](https://github.com/flipperdevices/flipperzero-firmware/blob/1.5.1/LICENSE)
is GPL-3.0; its libraries and assets also carry their own notices. The SDK and
toolchain are downloaded separately and are not included in this source snapshot.
The project license does not relicense those components. A future FAP distribution
must account for the exact linked SDK/runtime components and their applicable
notice and source requirements; no binary distribution is made by this preparation.

## Font measurement fixture

`tests/footer_font_metrics.h` contains ASCII width, advance and offset measurements
of `u8g2_font_haxrcorp4089_tr` from Flipper 1.5.1's `lib/u8g2/u8g2_fonts.c`.
The underlying font is [HaxrCorp 4089 by sahwar, 2009](https://fontstruct.com/fontstructions/show/192981/haxrcorp_4089),
licensed under [CC BY-SA 3.0](https://creativecommons.org/licenses/by-sa/3.0/).
The adaptation extracts numeric metrics for layout tests and does not include
glyph bitmap data. This fixture retains CC BY-SA 3.0, separately from the project's
Apache-2.0 code. Attribution does not imply endorsement.

## Tools and other fixtures

uFBT 0.2.6 and its downloaded dependencies retain their upstream terms; see
`requirements-build.txt`. Other packet and storage fixtures are synthetic project
test data. Private recordings and device logs are excluded.
