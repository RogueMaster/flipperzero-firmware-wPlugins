# Reader for AirTag

A Flipper Zero app that reads the NFC tag of an AirTag and shows what is on it.

An AirTag has an NFC tag so that anybody who finds it can open a link with a phone. The app reads that link and decodes the values in it:

- Whether the AirTag is paired with an owner
- Serial number and Bluetooth address (only if the AirTag is not paired)
- Anonymous public ID (only if the AirTag is paired)
- Battery level, firmware version, product ID and vendor ID
- The complete link

Other Find My items that have an NFC tag use a similar link and work too.

## How to use

1. Open **Apps > NFC > Reader for AirTag** and select **Read**.
2. Hold the white side of the AirTag to the back of the Flipper Zero.
3. Scroll with **Up** and **Down**, press **Right** to see the link, or **Left** to read again.

The AirTag needs a working battery. Its NFC tag does not respond without one.

## What it cannot do

- It cannot show the serial number of a paired AirTag. A paired AirTag only shares an anonymous ID that changes over time. Tap the AirTag with a phone to see the serial number and any message from the owner on Apple's page.
- It cannot tell whether an AirTag is in Lost Mode. No difference in the link is known.
- It cannot locate an AirTag, identify its owner, or change anything on it. The app only reads, and it saves nothing.

## How it works

An AirTag presents itself as an NFC Forum Type 4 tag. The release firmware has no reader for the content of these tags, so the app selects the NDEF application and reads the NDEF file itself. Tags without ISO-DEP support are read as Type 2 tags, which some other Find My items use.

The meaning of the values comes from these sources:

- [AirTag reverse engineering by Adam Catley](https://adamcatley.com/AirTag.html) for the links of paired and unpaired AirTags
- Find My Network Accessory Specification, Developer Preview R1, section 8 for the names of the values
- [Detecting Unwanted Location Trackers, IETF draft](https://datatracker.ietf.org/doc/draft-ietf-dult-accessory-protocol/) for the battery levels

Apple does not document the encoding of the AirTag firmware version. The app derives it from a published example, which is why the version has a **~** in front of it. The original value is shown as **Firmware ID**. Values with an unknown meaning are shown under their original name.

## Build

Install [uFBT](https://pypi.org/project/ufbt/), then run this in the project folder:

```bash
ufbt
```

To build, install and start the app on a connected Flipper Zero:

```bash
ufbt launch
```

The code that decodes the tag does not depend on the firmware. Its tests run on a computer and need a C compiler:

```bash
tests/run.sh
```

## License

[MIT](LICENSE)

This project is not affiliated with or endorsed by Apple Inc. AirTag and Find My are trademarks of Apple Inc.
