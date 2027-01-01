# Flipross

An unofficial **Flipper Zero** app that receives **Meross** sensors and hubs with the Flipper's internal
radio (434 MHz), without the internet, an account or extra hardware. It only listens and never transmits.

**This is an early version.** Only the water leak sensor MS400 and its hub were received so far. The goal is to
cover all Meross products that the Flipper can receive, such as door, temperature and smoke sensors, radiator valves
and sprinkler timers, and compatible devices of other brands. Until then the app shows them as unknown and records their data for analysis.

<img src="screenshots/ss0.png" width="256" alt="List of the devices">
<img src="screenshots/ss1.png" width="256" alt="Details of a leak sensor without an answer from its hub">
<img src="screenshots/ss2.png" width="256" alt="Details of a sensor known through its hub">
<img src="screenshots/ss3.png" width="256" alt="Details of a silent sensor of unknown type">

The screenshots show invented devices.

- Lists **hubs and sensors**, and shows which are **active**: state, time since the last message, and signal.
- Also lists sensors out of reach of the Flipper, if it hears the hub answer them.
- Shows the last message of each device, with its raw data.
- Warns when a sensor gets **no answer from its hub**.
- Vibrates when a leak sensor becomes wet.
- Saves all messages, and unknown signals, to the SD card.

**Do not rely on it as a leak alarm.** It can miss messages.

The radio protocol is described in [docs/protocol.md](docs/protocol.md). That document was created as part of this
project and is still a work in progress.

| Device | Shown |
| --- | --- |
| Leak sensor MS400 | wet or dry, buzzer setting, probable battery level |
| Hub | its acknowledgements |
| Other sensors | `?` or `ON?`/`OFF?`, and the raw bytes, as their format is unknown |

Products with only Wi-Fi, Bluetooth or Thread cannot be received. The
[list of devices](docs/protocol.md#8-devices) shows which ones use this radio.

Tested with Unleashed, two MS400 and one MSH300HK hub in Europe.

## Usage

[Build the app](#build-and-test), or copy `flipross.fap` to `apps/Sub-GHz/` on the SD card.

Devices appear by themselves when they send, also those of neighbours. An MS400 sends when it becomes wet or
dry, and usually about every 5 minutes. A hub is only seen when it answers a sensor. So a device that is missing or
silent is not necessarily dead. The app only receives and saves while it is open.

| Control | Action |
| --- | --- |
| Up/Down | Select a device |
| OK | Open or close its details |
| Back | Go back; in the list, close the app |

Each line shows the ID, the state, the time since the device last sent something, and the signal in dBm.

| Sign | Meaning |
| --- | --- |
| Filled dot | **Active**: it has sent something in the last 11 minutes. An MS400 can miss two of its regular reports before this ends. |
| Empty circle, `silent` | Nothing for longer than that. It may be out of reach, off, or of a type that rarely sends. |
| `hub` instead of dBm | The Flipper did not receive its last message, but heard the hub answer it. So the sensor works and has contact with the hub. |
| `!`, and `No hub answer` in the top line | The sensor repeats its report and no answer of the hub was heard: the hub is probably off or out of its reach. |
| `DRY?`, `WET?` | The last state received, which may have changed since. |

A hub counts as active when it answers a sensor. The top line shows how many devices are active, and counts valid messages
and unknown signals (`unk`). The list starts empty each time the app is opened.

The details of an MS400 also show whether its buzzer is on. The app shows a new setting when
the hub sends it to the sensor, which is at the next report, so after up to 5 minutes. `batt.` is a raw number, probably of the battery: the higher, the fuller. Values from 27 to 36 were seen so far.

## Files

In `apps_data/flipross/` on the SD card:

- `messages.csv`: every valid message with time, frequency, signal, IDs, type, raw payload and the whole frame. `DAMAGED` marks a Meross
  message with bit errors, usually from a device almost out of reach, with the raw bytes of the whole frame.
- `unknown.bin`: signals with the bit rate of Meross that could not be decoded, up to 4 MB. The format is described in
  [flipross.c](flipross.c).

**You can help** with a recording of any other Meross device: open the app, use the device, and note what you did
and when. The files contain the IDs of your devices, so replace them before you publish anything.

## Build and test

Needs [ufbt](https://github.com/flipperdevices/flipperzero-ufbt) with the SDK that matches your firmware's API
version.

```bash
ufbt          # build into dist/
ufbt launch   # build, install and start

# tests on a PC
gcc -std=c11 -Wall -Wextra -Werror -O1 -o /tmp/test_protocol tests/test_protocol.c && /tmp/test_protocol
gcc -std=c11 -Wall -Wextra -Werror -O1 -o /tmp/test_devices tests/test_devices.c && /tmp/test_devices
```

The `meross_*.h` files do not depend on the Flipper.

## License

MIT, see [LICENSE](LICENSE). Meross is a trademark of its owner; this project is not affiliated with it.
