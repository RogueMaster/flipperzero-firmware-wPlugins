# Hit the Number

A four-digit logic game for Flipper Zero. Guess the hidden number in nine tries.

## How to play

- Use the D-pad to select digits and press the center button to enter them. Each digit can appear only once in a guess. A number can start with zero.
- Select **OK** after entering four digits. A **bullseye** is a correct digit in the correct position. A **hit** is a correct digit in a different position.
- Select **GIVE UP** to reveal the number after confirming. Select **NEW** at the end of a round to play again.

## Build and install

With [uFBT](https://github.com/flipperdevices/flipperzero-ufbt) installed, run `ufbt` from the
repository root. Copy the resulting `dist/hit_the_number.fap` to the Flipper's
`apps/Games` folder and open it from the device's Apps menu.

To report a bug or suggest a change, use [GitHub Issues](https://github.com/ad2120/Hit-the-Number/issues).

## License and credits

Created by A Segal. Released under the [MIT License](LICENSE). Portions of the
UI setup are adapted from Derek Jamison's Basic Scenes tutorial. See the
[third-party notice](THIRD_PARTY_NOTICES.md) for attribution and license text.
