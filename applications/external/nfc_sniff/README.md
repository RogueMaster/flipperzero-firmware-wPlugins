# NFC Sniff for Flipper Zero

## What it does

NFC Sniff eavesdrops the conversation between a reader and a tag without participating in it. Start it, hold the Flipper Zero near the two, and press OK when the reader and the tag are done. It saves the trace into a .sniff file, which you can open again under Saved, or read as text on a computer.

It currently supports ISO 14443A and ISO 14443B at the standard 106 kbit/s, ISO 15693 including iCLASS (PicoPass) cards, and FeliCa. Please leave pin 5 on the Flipper's header disconnected while sniffing, because the app uses it internally.

## Credit

This app is largely inspired by the work of [@noproto](https://github.com/noproto) and [@soeinova](https://github.com/soeinova) in the Fantasi firmware. This repo is more of a fork of [their first implementation of NFC sniffing on Flipper Zero](https://github.com/soeinova/Fantasi/blob/dev/platforms/flipper/rfid.c) ported into a FAP, with some tweaks here and there.
