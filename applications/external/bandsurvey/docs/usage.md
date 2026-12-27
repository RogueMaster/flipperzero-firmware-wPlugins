# Flipper Survey

Flipper Survey records received signal strength across the three Sub-GHz windows supported by the built-in CC1101. Each sweep visits 424 frequency centers. The report measures repeated visits, so a short signal between visits can go undetected.

## Build

Use Python 3.10 or newer, a C compiler for the host tests, and an ARM GNU bare-metal toolchain with GCC, binutils and Newlib headers. The tested ARM compiler is GCC 13.2.1. Use the F7 SDK for Unleashed `unlshd-098` (API 88.39).

Public SDK archive

https://github.com/DarkFlippers/unleashed-firmware/releases/download/unlshd-098/flipper-z-f7-sdk-unlshd-098.zip

Expected SHA-256

```
0bf7890db76aa8422816eb3efda02d4ce4b35b79f872831ec00137278e827033
```

Check the archive hash and extract it before building. The extracted `sdk_headers` folder contains `sdk.opts`. Set `SDK` to that folder (the parent of `f7_sdk`) and `ARM_BIN` to the folder containing the `arm-none-eabi-*` programs. Run from the repository root. If the toolchain has separate Newlib headers, add `--newlib` with their directory to each build command.

```sh
python3 -B tools/build_fap.py --sdk "$SDK" --toolchain "$ARM_BIN" --out build
python3 -B tools/build_fap.py --sdk "$SDK" --toolchain "$ARM_BIN" --out build-abort --abort-before-marker
```

The build uses the supplied SDK's compile and link options and checks the compact FAP's metadata and undefined imports. It rejects imports outside the enabled API and known Sub-GHz transmit API families. It needs no network access. Each output directory must be new. The production app is `build/bandsurvey.fap`. The other build creates `build-abort/bandsurvey_abort_test.fap` and intentionally stops after one synced sweep, before writing the final marker.

## Host tests

```sh
python3 -B -m unittest host.test_survey
test_build_dir=$(mktemp -d)
cc -std=c11 -Wall -Wextra -Werror -O2 -Idevice device/survey.c device_tests/test_survey.c -o "$test_build_dir/test_survey"
"$test_build_dir/test_survey" "$test_build_dir/complete.sgs"
cc -std=c11 -Wall -Wextra -Werror -O2 -DBANDSURVEY_TEST_ABORT_BEFORE_MARKER -Idevice device/survey.c device_tests/test_survey.c -o "$test_build_dir/test_abort"
"$test_build_dir/test_abort" "$test_build_dir/incomplete.sgs"
python3 -B host/survey.py "$test_build_dir/complete.sgs" "$test_build_dir/incomplete.sgs" --output "$test_build_dir/report" --label complete --label interrupted
```

The synthetic interrupted recording must report incomplete integrity. The complete recording must report verified integrity and usable quality. Open the generated `report.html` offline.

## Record

Use a Flipper Zero F7 running Unleashed API 88.39. Install the production `bandsurvey.fap` in `SD Card/apps/Sub-GHz/Analyzers/` using the qFlipper File manager. Create the `Analyzers` folder if it is absent. This app stores recordings in `SD Card/apps_data/bandsurvey/`, separate from existing apps and recordings. These directories are `/ext/apps/Sub-GHz/Analyzers/` and `/ext/apps_data/bandsurvey/` on the device.

1. Open Apps > Sub-GHz > Analyzers > Flipper Survey. Press and release OK to start.
2. Leave the device recording. Watch the activity indicator and counts for progress.
3. Hold OK for at least 1.2 seconds to stop. Wait for Saved or Incomplete.
4. Press Back to exit. Connect through USB and use the qFlipper file manager to copy the new `.sgs` recording from the SD card to the computer. Keep the original file.

For command-line downloads, use `storage read_chunks` with a binary-aware client that handles the prompts and verifies the transferred bytes. Never enter binary read commands directly in a terminal. Ordinary `storage read` on binary recordings can exhaust the device's memory.

See the [recording format](format.md) for the file layout and integrity checks. A battery-powered unattended recording of more than 30 minutes and a controlled interruption have been tested on a Flipper Zero F7 running Unleashed `unlshd-098e`, API 88.39. Tests of calibrated receiver sensitivity, low-battery behavior, and recovery from actual power loss remain open.

## Read a local report

The host tool reads `.sgs` files and legacy RF Survey CSV files using Python 3.10 or newer. Run a single recording or pass two recordings for a comparison. Use a new output directory for each run. On Windows, use `py -3` in place of `python3`.

```sh
python3 -B host/survey.py recording.sgs --output report-single --label desk
python3 -B host/survey.py first.sgs second.sgs --output report-comparison --label first --label second --motion stationary --motion stationary
```

Open `report.html` in a browser. `summary.json` holds the same calculations in a machine-readable format. Use `--help` to see available settings and range options. A legacy CSV can prove observations and coverage, but its missing final marker leaves completion unknown. Supply independently established bandwidth evidence with `--legacy-bandwidth-hz` and `--bandwidth-evidence` if comparing legacy files. An incomplete or corrupt new recording can be inspected, but it cannot qualify for comparison.

## Interpret the results

Each report gives two independent results.

- File integrity can be verified, incomplete, corrupt, or unknown. A verified SGS1 file has a valid final marker, row count, and checksum. Legacy CSV files have unknown completion because they lack that marker.
- Survey quality can be usable, limited, or invalid. A usable full-band survey requires the full frequency grid, at least 20 sweeps with every center valid, at least 95% valid visits in each band overall, and no sweep interval or duration over 10 seconds. If no valid samples remain, quality is invalid. All other recordings have limited quality.

A comparison requires usable quality on each side, acceptable file integrity, and matching frequency centers, nominal bandwidth, gain, settling time, and preset. It excludes duplicate files and recordings that stopped because of a radio fault or worker stall. The extra 348 MHz center in an SGS1 file is excluded when comparing with a legacy CSV. Differences or unknown values in elapsed time, power, and motion appear as warnings.

For each range, the tool takes the strongest valid reading in each sweep that measured every required center. It compares the median of those readings between runs. A supported change requires at least 20 eligible sweeps in each recording and a median difference of at least 6 dB in the same direction overall and in both chronological halves. A comparison that falls below that test reports no supported change. These are screening rules for repeatable observations, without a statistical significance or calibrated accuracy claim.

The default threshold is -85 dBm. A less negative reading means greater received power. The fraction above the threshold measures the share of valid visits with a reading strictly greater than the threshold. It cannot establish airtime. Missing readings are excluded from the denominator.

Reports contain measurements, recording times, and labels. Use generic labels if you intend to share them. The report and the raw `.sgs` file may disclose information about your radio environment. Keep them local unless you intend to share that information.
