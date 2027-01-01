<img src="docs/icon_preview.png" align="right" width="72" alt="">

# RAW to BinRAW

Convert Flipper Zero Sub-GHz RAW recordings to BinRAW directly on the microSD card. Inspect pulse timing, keep the original preset or let the app select an OOK rate. The app writes a new file beside the recording and never transmits.

[**Download v1.1.1**](https://github.com/famedmind/flipper-raw-to-binraw/releases/tag/v1.1.1) · [Инструкция на русском](README.ru.md)

## Install on Flipper Zero

Built for **Unleashed · F7 · API 88.39**. Other firmware builds may require recompilation.

1. Extract [the SD archive](https://github.com/famedmind/flipper-raw-to-binraw/releases/download/v1.1.1/RAW_to_BinRAW_1.1.1_SD.zip) to the card root, or copy [raw_to_bin.fap](https://github.com/famedmind/flipper-raw-to-binraw/releases/download/v1.1.1/raw_to_bin.fap) into `apps/Sub-GHz/`.
2. Open **Apps → Sub-GHz → RAW to BinRAW** and choose a RAW `.sub` file under `subghz/`.
3. Review the analysis, select **Next** and press **Save**. For example, `bell.sub` produces `bell_Bin.sub`. Existing files get a numbered sibling.

## Conversion modes

| Mode | What it does |
| --- | --- |
| Auto | Measures steady OOK pulse frequency and duty cycle, then chooses a modem rate based on the shortest output interval. Keeps the carrier frequency from the file. |
| Orig | Keeps the source preset and skips generic tone synthesis. Use it to compare results with Auto. |
| Volpe | Generates a fixed 327.7 MHz profile with a 32,768 Hz pulse train. This manual option appears for 326–328 MHz captures. Choose Auto for other devices. |

A RAW recording cannot reveal edges missed by the receiver. **No steady OOK tone** can be normal for variable-width data. Check the preview before saving. **Exact** preserves the durations, **Approx.** reports the maximum rounding error, **Repeated block** keeps one repeating pattern and **Rebuilt tone** uses average timing without individual gaps.

The reader accepts RAW v1 files up to 8 MiB. Output is limited to 4,096 bits and 2,560 intervals. If no representation fits, try a shorter capture. Only use recordings from equipment you own or have permission to test.

## Build and test

With [uFBT](https://github.com/flipperdevices/flipperzero-ufbt) configured for the Unleashed SDK, run the following in the repository root. The release build used SDK revision `8024ab70`.

```sh
ufbt
python tests/check.py
```

The build produces `dist/raw_to_bin.fap`. The host tests require Python 3.11+ and a C11 compiler. Set `CC` to the compiler executable if needed. They compile the same converter as the app and independently unpack its output. Private recordings are optional and excluded from this repository. Hardware operation and the on-device interface are outside the host tests.
