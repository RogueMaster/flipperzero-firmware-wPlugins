# Flipper Survey

Record Sub-GHz signal strength with a Flipper Zero and explore the results in an offline browser report. Flipper Survey automatically sweeps 300–348 MHz, 387–464 MHz, and 779–928 MHz using the built-in CC1101 receiver. It visits 424 frequency centers per sweep and saves the readings to the SD card.

<table>
<tr>
<td align="center"><img src="docs/screenshots/ready.png" alt="Flipper Survey ready screen with frequency bands, log limit, and OK to start" width="190"><br>Ready</td>
<td align="center"><img src="docs/screenshots/recording.png" alt="Flipper screen showing an active recording with elapsed time and sweep counts" width="190"><br>Recording</td>
<td align="center"><img src="docs/screenshots/saved.png" alt="Flipper screen confirming that a complete recording was saved" width="190"><br>Saved</td>
<td align="center"><img src="docs/screenshots/incomplete.png" alt="Flipper screen identifying an incomplete recording after a controlled interruption" width="190"><br>Incomplete</td>
</tr>
</table>

## Quick start

### 1. Install

Flipper Survey targets the Flipper Zero F7 with Unleashed firmware API 88.39. If the firmware rejects the app, make sure the firmware API matches 88.39.

When a release archive named `Flipper-Survey-F7-88.39.zip` is available, download and unpack it. It contains the installable `bandsurvey.fap` at the top level and the host report tool. If you downloaded the GitHub source archive, follow the [build instructions](docs/usage.md#build) to create the FAP first.

1. Connect the Flipper Zero to your computer by USB and open qFlipper.
2. In qFlipper's File manager, open `SD Card/apps/Sub-GHz/Analyzers/` and copy `bandsurvey.fap` there. Create the `Analyzers` folder if it is absent.
3. On the Flipper, open Apps > Sub-GHz > Analyzers > Flipper Survey.

The official qFlipper guide is at https://docs.flipper.net/zero/qflipper.

### 2. Record

1. Press and release OK to start.
2. Leave the Flipper recording. The screen shows elapsed time and sweep counts.
3. Hold OK for at least 1.2 seconds to stop. Wait for Saved or Incomplete, then press Back.
4. In the qFlipper File manager, open `SD Card/apps_data/bandsurvey/`. Copy the new `.sgs` file to your computer. For the example below, name the copy `recording.sgs` and place it in the unpacked release or source folder.

Keep the original recording on the SD card. A recording marked Incomplete may still contain readable sweeps.

### 3. Open the report

Use Python 3.10 or newer. The report tool uses only the Python standard library. Open a terminal in the folder that contains `host/` and `recording.sgs`.

**Windows (PowerShell)**

```powershell
py -3 -B host/survey.py recording.sgs --output report
```

**macOS and Linux**

```sh
python3 -B host/survey.py recording.sgs --output report
```

Open `report/report.html` in your browser. The output folder must be new. The tool also writes a machine-readable `report/summary.json`.

![Example offline report generated from synthetic signal readings](docs/screenshots/report.png)

The report describes coverage, missing readings, stronger frequencies, signal changes, and recording quality. It can also compare two recordings and read compatible RF Survey CSV files. See the [usage guide](docs/usage.md#read-a-local-report) for comparison options.

## What to expect

- Flipper Survey receives only. It uses AM650 with automatic gain and a nominal 650 kHz receiver bandwidth.
- Each reading measures a narrow frequency range at one instant. A short transmission can occur between visits and go undetected. Frequencies alone cannot identify a transmitter. Received strength does not establish calibrated sensitivity or airtime.
- File integrity and measurement quality are reported separately. Incomplete recordings remain available for inspection and cannot qualify for comparison.
- The tool runs locally, without a hosted service or account. The raw recordings and reports may still reveal radio activity, recording times, power transitions, and any labels you enter. Review them before sharing.

A battery-powered survey and a controlled interruption have been tested on a Flipper Zero F7 running Unleashed `unlshd-098e`, API 88.39, including an unattended run of more than 30 minutes. Receiver sensitivity across all bands, low-battery behavior, and recovery from actual power loss remain unverified.

## Development

[Build and run host tests](docs/usage.md) · [Recording format](docs/format.md)

Thanks to tbelbek for RF Survey and its legacy CSV format, which Flipper Survey can read. The upstream project is at https://github.com/tbelbek/flipper-rf-survey.

Flipper Survey is released under the [MIT License](LICENSE).
