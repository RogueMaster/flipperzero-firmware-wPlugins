# Meshtastic for Flipper Zero

The official Meshtastic app for the Flipper Zero. Wire a Meshtastic radio to the Flipper's
GPIO pins, and the Flipper becomes a pocket client for the mesh: read and send messages, see
who is around and how far away, put them on a map, and use the Flipper's own NFC, Sub-GHz
radio, speaker and vibration motor with the mesh.

<p>
<img src="screenshots/catalog/home.png" width="256" alt="Home">
<img src="screenshots/catalog/map_overview.png" width="256" alt="Map">
<img src="screenshots/catalog/band_scan.png" width="256" alt="Band noise scan">
</p>

## What you need

- A Flipper Zero on the current release firmware.
- A Meshtastic radio wired to the Flipper's GPIO header: the radio's TX to pin 14 (RX), its
  RX to pin 13 (TX), and GND to GND. The app turns on the Flipper's 5 V pin (pin 1), which
  can power the radio.
- On the radio, the Serial module set up for the app, from a phone app or the CLI:

  ```sh
  meshtastic --set serial.enabled true --set serial.mode PROTO --set serial.baud BAUD_115200
  ```

  The app talks at 115200 baud; Settings > Baud changes it to match a radio set otherwise.

## Install

From the Flipper app catalog: in [Flipper Lab](https://lab.flipper.net/apps) or the Flipper
mobile app, find Meshtastic under GPIO and install it. It appears on the Flipper in Apps >
GPIO.

Or build it yourself: see [docs/development.md](docs/development.md).

## Getting around

- **Left and Right** page through the main screens: Home, Messages, Nodes, Channels and
  433 MHz sensors.
- **OK** opens what is selected; **Back** goes up a level, and from Home out of the app.
- **Hold OK** on Home (or press Down) for the menu: Map, Settings, Badge, Poll, Desk clock,
  Phrase sets, Huddle and Crowd gauge.
- Home shows the radio, its battery, the nodes online, channel use and airtime, and TX and
  RX lights; with new messages it says how many, and OK reads them.
- Until a radio answers, the app says what it sees on the pins, to tell a wiring fault from
  a settings one.

```mermaid
flowchart LR
    none["No radio"] -- "frames come" --> sync["Syncing"]
    sync --> home["Home"]
    home -- "Right" --> msgs["Messages"]
    msgs -- "Right" --> nodes["Nodes"]
    nodes -- "Right" --> chans["Channels"]
    chans -- "Right" --> sensors["433 MHz sensors"]
    sensors -- "Right" --> home
    home -- "Down, or hold OK" --> menu["Menu"]
    home -- "OK, with new messages" --> msgs
```

<table>
<tr><td align="center"><img src="screenshots/home.png" width="256" alt="Home"><br>Home</td><td align="center"><img src="screenshots/menu.png" width="256" alt="Menu"><br>Menu</td><td align="center"><img src="screenshots/no_radio.png" width="256" alt="No radio"><br>No radio</td></tr>
<tr><td align="center"><img src="screenshots/syncing.png" width="256" alt="Syncing"><br>Syncing</td></tr>
</table>

The menu:

```mermaid
flowchart TB
    menu["Menu"] --> map["Map"]
    menu --> settings["Settings"]
    menu --> badge["Badge"]
    menu --> poll["Poll"]
    menu --> clock["Desk clock"]
    menu --> phrases["Phrase sets"]
    menu --> huddle["Huddle"]
    menu --> crowd["Crowd gauge"]
```

## Messages

- The newest messages with who sent them, the channel or "Direct", and how long ago; OK
  shows one in full.
- Reply from the radio's canned messages, a phrase set, the Flipper's keyboard, or by keying
  Morse. A sent message shows "..." until the radio reports it delivered.
- Emoji are drawn as pictures, about 1,400 of them, in names and messages.
- Templates in canned messages are filled in as they go: `{time}`, `{battery}`, `{snr}` and
  `{nodes}`.
- Phrase sets: lists of canned messages as files on the SD card (hiking, event and festival
  to start with, and add your own, one message a line, in `apps_data/meshtastic/phrases`);
  pick one and it becomes the radio's canned messages.

```mermaid
flowchart LR
    msgs["Messages"] -- "OK" --> msg["Message"]
    msgs -- "hold OK" --> canned["Canned messages"]
    msg -- "OK: reply" --> canned
    canned -- "Type a message..." --> keyboard["Keyboard"]
    canned -- "Key in Morse..." --> keyer["Morse keyer"]
```

<table>
<tr><td align="center"><img src="screenshots/messages.png" width="256" alt="Messages"><br>Messages</td><td align="center"><img src="screenshots/message.png" width="256" alt="Message"><br>Message</td><td align="center"><img src="screenshots/canned.png" width="256" alt="Canned messages"><br>Canned messages</td></tr>
<tr><td align="center"><img src="screenshots/keyboard.png" width="256" alt="Keyboard"><br>Keyboard</td><td align="center"><img src="screenshots/morse_keyer.png" width="256" alt="Morse keyer"><br>Morse keyer</td><td align="center"><img src="screenshots/phrase_sets.png" width="256" alt="Phrase sets"><br>Phrase sets</td></tr>
</table>

## Nodes

- Every node the radio knows, most recently heard first. A node's page has its distance and
  direction from you ("2.3 km NE"), hops or signal, battery and sensor readings.
- Traceroute: who relayed the way there and back, and how well each hop was heard.
- Friends: mark a node, and the Flipper buzzes and blinks green when it comes back in range.
- Key fingerprints: a node's public key as four emoji, to compare with someone in person.

```mermaid
flowchart LR
    nodes["Nodes"] -- "OK" --> node["Node"]
    node -- "OK" --> nodemenu["Node menu"]
    node -- "hold OK" --> trace["Traceroute"]
    nodemenu -- "Send a message" --> canned["Canned messages"]
    nodemenu -- "Show on map" --> map["Map"]
    nodemenu -- "Trace the route" --> trace
```

<table>
<tr><td align="center"><img src="screenshots/nodes.png" width="256" alt="Nodes"><br>Nodes</td><td align="center"><img src="screenshots/node.png" width="256" alt="Node"><br>Node</td><td align="center"><img src="screenshots/node_key.png" width="256" alt="Node with key fingerprint"><br>Node with key fingerprint</td></tr>
<tr><td align="center"><img src="screenshots/node_menu.png" width="256" alt="Node menu"><br>Node menu</td><td align="center"><img src="screenshots/traceroute.png" width="256" alt="Traceroute"><br>Traceroute</td></tr>
</table>

## Map

Every node that shares its position, on an offline map from the SD card: roads, rail,
shorelines and town names from [Protomaps](https://protomaps.com) (OpenStreetMap data). Open
it from the menu for the whole mesh, or with "Show on map" on a node for that node, circled.
The arrows pan, OK zooms in and a held OK zooms out. Without a map file, the nodes are shown
on a blank one.

<table>
<tr><td align="center"><img src="screenshots/map.png" width="256" alt="Map"><br>Map</td></tr>
</table>

### Making a map

The map is a file you make once for your area, with the
[pmtiles CLI](https://docs.protomaps.com/pmtiles/cli) and `tools/mapslim.py` from this
repository (`pip install pmtiles mapbox-vector-tile shapely`):

```sh
pmtiles extract https://build.protomaps.com/20261225.pmtiles area.pmtiles \
    --bbox=-108.0,33.9,-107.05,34.35 --maxzoom=14   # west,south,east,north
python3 tools/mapslim.py area.pmtiles map.pmtiles
```

Copy `map.pmtiles` to the SD card as `apps_data/meshtastic/map.pmtiles` (with qFlipper or the
mobile app's file manager). The box above, the country around the Very Large Array in New
Mexico, makes about 550 KB. Pick a recent build from
[maps.protomaps.com/builds](https://maps.protomaps.com/builds/).

## NFC

- **Add a contact** by holding the Flipper to a tag or a phone showing a Meshtastic contact
  link; the contact and its key go to the radio, as scanning its QR code would. Hold OK on
  Nodes to start.
- **Share your contact** from your own radio's page: write a tag, let a phone read the
  Flipper itself, or show a QR code.
- **Channels**: join the channels on a tag (add the new ones, or take the whole set), or
  share yours the same way.
- **Huddle**: one press makes a private channel and turns the Flipper into a tag that adds
  it; friends tap and they are on it.
- **Badge**: your name large, with Chirpy. The Flipper is your contact tag the whole time;
  tap two badges together and each collects the other. Hidden tags holding `hunt:<name>`
  make a scavenger hunt.
- **Location tags**: set the radio's position from a `geo:` tag, or write its position to
  one.

```mermaid
flowchart LR
    nodes["Nodes"] -- "hold OK" --> add["Add contact"]
    nodes -- "OK on this radio" --> mine["This radio"]
    mine -- "OK" --> minemenu["This radio menu"]
    minemenu -- "Share contact" --> share["Share: tag, phone, QR"]
    minemenu -- "Location tag" --> place["Location tag"]
    chans["Channels"] -- "Join by NFC" --> join["Join"]
    chans -- "Share by NFC" --> share
```

<table>
<tr><td align="center"><img src="screenshots/add_contact.png" width="256" alt="Add contact"><br>Add contact</td><td align="center"><img src="screenshots/this_radio.png" width="256" alt="This radio"><br>This radio</td><td align="center"><img src="screenshots/this_radio_menu.png" width="256" alt="This radio menu"><br>This radio menu</td></tr>
<tr><td align="center"><img src="screenshots/share_tag.png" width="256" alt="Share: NFC tag"><br>Share: NFC tag</td><td align="center"><img src="screenshots/share_phone.png" width="256" alt="Share: phone"><br>Share: phone</td><td align="center"><img src="screenshots/share_qr.png" width="256" alt="Share: QR code"><br>Share: QR code</td></tr>
<tr><td align="center"><img src="screenshots/channels.png" width="256" alt="Channels"><br>Channels</td><td align="center"><img src="screenshots/join.png" width="256" alt="Join by NFC"><br>Join by NFC</td><td align="center"><img src="screenshots/huddle.png" width="256" alt="Huddle"><br>Huddle</td></tr>
<tr><td align="center"><img src="screenshots/badge.png" width="256" alt="Badge"><br>Badge</td><td align="center"><img src="screenshots/location_tag.png" width="256" alt="Location tag"><br>Location tag</td></tr>
</table>

## The Flipper's radios

- **Band noise scan** (on Channels): the Flipper's Sub-GHz radio sweeps the LoRa band
  (902-928 or 863-870 MHz) and graphs the noise floor and peaks in every slot, to see what is
  in the way. Left and Right move the cursor, OK clears the peaks, a held OK changes band.
- **433 MHz weather sensors** (Settings > 433 sensors): cheap outdoor thermometers (Nexus-TH
  and its rebrands, Acurite 606TX, GT-WT-02 / Auriol) are picked up, and OK on one has the
  radio relay it onto the mesh as its environment telemetry.

```mermaid
flowchart LR
    chans["Channels"] -- "Band noise scan" --> band["Band noise scan"]
    chans -- "Right" --> sensors["433 MHz sensors"]
```

<table>
<tr><td align="center"><img src="screenshots/band_scan.png" width="256" alt="Band noise scan"><br>Band noise scan</td><td align="center"><img src="screenshots/sensors.png" width="256" alt="433 MHz sensors"><br>433 MHz sensors</td></tr>
</table>

## Alerts

- A new message blinks the LED; a direct message also buzzes and lights the screen.
- Speaker: the radio's own ringtone for direct messages and bells, a chirp for the rest.
- Alarm: a detection sensor (a tripwire node), or a message with a bell, takes the screen
  with a siren, strobe and vibration until you answer it. Settings > Alarm picks what sets
  it off: off, detection sensors, or sensors and alert bells. A sensor's routine state
  report does not.
- Morse vibro: messages read out in Morse on the vibration motor, to feel in a pocket.
- Desk clock: the time, the date and the last message, large, whenever the Flipper is on USB
  power (Settings > Desk clock).

```mermaid
flowchart LR
    any["Any screen"] -- "a sensor's alert, or a bell" --> alarm["Alarm: siren, strobe, buzz"]
    alarm -- "OK or Back" --> msgs["Messages"]
```

<table>
<tr><td align="center"><img src="screenshots/alarm_sensor.png" width="256" alt="Alarm: detection sensor"><br>Alarm: detection sensor</td><td align="center"><img src="screenshots/alarm_bell.png" width="256" alt="Alarm: alert bell"><br>Alarm: alert bell</td><td align="center"><img src="screenshots/desk_clock.png" width="256" alt="Desk clock"><br>Desk clock</td></tr>
</table>

## Logging and capture

Everything is kept on the SD card, in `apps_data/meshtastic`, to read on a computer later.

- **Message log**: every message sent and received, as a line in `messages.txt`: the date and
  time, who sent it, the channel or the person it went to, and the text, emoji included.
  Settings > Log to SD turns it off.
- **Node store**: every node ever heard, room for 4096, beyond the 64 the Flipper holds in
  memory. A node that comes back into range comes back with its name and position. The crowd
  gauge counts the day's nodes from it.
- **Packet capture**: Settings > Capture records every packet the radio passes to the
  Flipper, with its timing, into a new `.mtcap` file each time it is switched on. The
  [Meshtastic MCP](https://github.com/meshtastic/meshtastic-mcp) replay tool plays a capture
  back as a live radio, so a walk through a busy mesh becomes something to test against at a
  desk.

## More

- Polls: send a question with numbered answers, and the replies are tallied as bars.
- Crowd gauge: how many different nodes were heard today, and when.
- Radio clock: the radio gets the Flipper's time, so a radio without GPS knows the time
  before a phone ever connects.
- Flipper CLI, over USB while the app runs: `mesh send`, `mesh ch`, `mesh dm` and
  `mesh nodes`.
- Chirpy keeps you company, and his mood follows the mesh.

<table>
<tr><td align="center"><img src="screenshots/poll.png" width="256" alt="Poll"><br>Poll</td><td align="center"><img src="screenshots/crowd_gauge.png" width="256" alt="Crowd gauge"><br>Crowd gauge</td></tr>
</table>

## Settings

Hold OK on Home, then Settings: the alerts (buzz, LED, speaker, alarm, friends, Morse
vibro), logging and capture, the 433 MHz receiver, the Morse keyer and its speed, the desk
clock, the radio's clock and the Flipper's time zone, and the line's baud rate.

```mermaid
flowchart LR
    home["Home"] -- "Down" --> menu["Menu"] -- "Settings" --> settings["Settings"]
```

<table>
<tr><td align="center"><img src="screenshots/settings_1.png" width="256" alt="Settings"><br>Settings</td><td align="center"><img src="screenshots/settings_2.png" width="256" alt="Settings (2)"><br>Settings (2)</td><td align="center"><img src="screenshots/settings_3.png" width="256" alt="Settings (3)"><br>Settings (3)</td></tr>
<tr><td align="center"><img src="screenshots/settings_4.png" width="256" alt="Settings (4)"><br>Settings (4)</td></tr>
</table>

## Files on the SD card

All in `apps_data/meshtastic`:

| File | What it is |
| --- | --- |
| `messages.txt` | The message log |
| `nodes.db` | The node store |
| `capture-DATE-TIME.mtcap` | Packet captures |
| `settings.txt` | The settings |
| `phrases/` | Phrase sets, one message a line |
| `polls.txt` | Polls: `Question?\|answer\|answer`, one a line |
| `badge.txt` | The badges and hunt tags collected |
| `map.pmtiles` | The map, if you made one |

## Credits

- Emoji pictures from [Noto Emoji](https://github.com/googlefonts/noto-emoji) (Google, SIL
  Open Font License 1.1).
- 433 MHz sensor decoders ported from Flipper's Weather Station app (GPL-3.0).
- Map data from [OpenStreetMap](https://www.openstreetmap.org/copyright) contributors (ODbL),
  via [Protomaps](https://protomaps.com).

## License

GPL-3.0. See [LICENSE](LICENSE).

The Meshtastic® name, logo and Chirpy are trademarks and are not covered by the GPL. The
originals are in the [Meshtastic design repository](https://github.com/meshtastic/design).
