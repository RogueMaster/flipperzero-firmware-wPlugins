# Meshtastic

The official Meshtastic app for the Flipper Zero. Wire a Meshtastic radio to the Flipper's GPIO serial port and read and send messages, see the nodes around you, and use the Flipper's NFC, Sub-GHz radio and buzzer with the mesh.

## What you need

- A Meshtastic radio wired to the Flipper's GPIO header: the radio's TX to pin 14, its RX to pin 13, and GND to GND. The app turns on the Flipper's 5 V pin (pin 1), which can power the radio.
- On the radio: the Serial module enabled, mode PROTO, and the baud rate set to match the app's (115200 by default; Settings > Baud changes it).

## Features

- **Messages:** the newest messages with who sent them, the channel or Direct, and how long ago. A sent message shows when the radio has delivered it.
- **Replies:** the radio's canned messages, the Flipper's keyboard, or Morse keyed on the OK button.
- **Emoji:** about 1,400, drawn as pictures in names and messages.
- **Templates:** {time}, {battery}, {snr} and {nodes} in a canned message are filled in as it is sent.
- **Phrase sets:** canned message lists as files on the SD card (hiking, event and festival to start with; add your own, one message a line); pick one and it becomes the radio's.
- **Nodes:** every node the radio knows, with distance and direction from you, hops or signal, battery and sensor readings.
- **Traceroute:** who relayed the way to a node and back, and how well each hop was heard.
- **Friends:** mark a node, and the Flipper buzzes and blinks green when it comes back in range.
- **Key fingerprints:** a node's public key as four emoji, to compare with someone in person.
- **Map:** every node on an offline map, from a Protomaps file you put on the SD card. Hold OK on the home screen and press OK again, or pick Show on map on a node. See the project page for how to make a map file.
- **Add a contact by NFC:** hold the Flipper to a tag or a phone with a Meshtastic contact link.
- **Share your contact:** write a tag, let a phone read the Flipper itself, or show a QR code.
- **Join and share channels by NFC:** add the channels on a tag, or take the whole set; share yours the same way.
- **Huddle:** one press makes a private channel and turns the Flipper into a tag that adds it.
- **Badge:** your name large, with Chirpy. Tap two badges together to collect each other; hidden hunt tags make a scavenger hunt.
- **Location tags:** set the radio's position from a geo tag, or write its position to one.
- **Band noise scan:** the Flipper's Sub-GHz radio sweeps the LoRa band and graphs the noise and peaks in every slot.
- **433 MHz weather sensors:** cheap outdoor thermometers picked up and relayed onto the mesh as telemetry.
- **Notifications:** the LED for every message; vibration and the screen for direct ones.
- **Speaker:** the radio's own ringtone for direct messages and bells, a chirp for the rest.
- **Alarm:** a detection sensor or an alert bell takes the screen with a siren, strobe and vibration.
- **Morse vibro:** messages read out in Morse on the vibration motor, to feel in a pocket.
- **Desk clock:** the time, the date and the last message, large, while the Flipper is on USB power.
- **Polls:** send a question with numbered answers, and the replies are tallied as bars.
- **Crowd gauge:** how many different nodes were heard today, and when.
- **Radio clock:** the radio gets the Flipper's time, so one without GPS knows it before a phone connects.
- **Flipper CLI:** send messages and list nodes over USB while the app runs.
- **Chirpy:** keeps you company, and his mood follows the mesh.

## Logging and capture

Everything is kept on the SD card, in apps_data/meshtastic, to read on a computer later.

- **Message log:** every text message, sent and received, is added to messages.txt as one line: the date and time, who sent it, the channel or the person it went to, and the text, emoji included. A record of a hike, an event or a festival. Settings > Log to SD turns it off.
- **Node store:** every node ever heard is kept, room for 4096, beyond the 64 the Flipper holds in memory. When one comes back into range, its name and position come back with it. The crowd gauge counts the day's nodes from it.
- **Packet capture:** Settings > Capture records every packet the radio passes to the Flipper, with its timing, into a new .mtcap file each time it is switched on. The Meshtastic MCP server's replay tool plays a capture back as a live radio, so a walk through a busy mesh becomes something to test the app, or a phone app, against at a desk.

Settings, phrase sets and polls live in the same folder, and the optional map goes there as map.pmtiles.

## Credits

Emoji pictures are made from Noto Emoji (Google, SIL Open Font License 1.1). The weather sensor decoders are ported from Flipper's Weather Station app (GPL-3.0). Map data is from OpenStreetMap contributors (ODbL), via Protomaps.

Source code and documentation: [github.com/meshtastic/meshtastic-flipper](https://github.com/meshtastic/meshtastic-flipper)
