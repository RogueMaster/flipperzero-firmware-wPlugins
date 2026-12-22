# Signalmon for Flipper Zero

Signalmon is an offline pixel-art creature-collecting game for Flipper Zero. Explore using compatible NFC, 125 kHz RFID, infrared and Sub-GHz signals to discover creatures, grow your collection, and unlock cosmetic forms.

![Signalmon screen previews](screens_preview_v3_240_opt.png)
<img width="1648" height="927" alt="image" src="https://github.com/user-attachments/assets/c5338f7d-62ed-4c6b-8d8e-ce3de8f92781" />


## Gameplay

- Discover **240 species** in four categories and complete the Signalpedia.
- Collect duplicates or convert them into Signal Bits.
- Buy upgrade items, level creatures up to level 30, and unlock visual forms.
- Choose a team, earn collection rewards, and use Demo Mode without hardware.
- This version is focused on collecting: there are no battles or relationship mechanics.

## Download and install

Choose the build compatible with your firmware API:

- [Signalmon v1.3 — API 87](v1.3_api87_signalmon.fap)
- [Signalmon v1.3 — API 88](v1.3_api88_signalmon.fap)
- [Complete v1.3 source archive](v1.3_signalmon_source.zip)

Copy the matching `.fap` to `/ext/apps/Games/` on your Flipper Zero microSD card, then open **Apps → Games → Signalmon**. Firmware and hardware compatibility can vary. Back up `/ext/apps_data/signalmon/` before upgrading.

The project owner reports v1.2 working on a physical Flipper. **v1.3 and individual scan methods have not yet been independently verified on hardware.** Please report your firmware version and what you tested when opening an issue.

### Build checksums (SHA-256)

- API 87: `91e34edf68ddd402d72e94397a6224c6ca03808f6dedb198d1895099492672c9`
- API 88: `a4194cde2183e84171234c95600a8f12a8923a5f2b8e9e3ff911f4eb1515d385`

## Scanning and limitations

For supported stable identifiers, the game maps scan information to a repeatable species and rarity. Some sources use fallback behavior:

- **NFC:** when a UID cannot be read, the app can fall back to protocol information. Different cards with the same detected protocols may produce the same encounter.
- **RFID:** supported 125 kHz tag data is used when available; when unavailable the app may fall back to protocol information.
- **Infrared:** decoded signals are used when available. For some undecoded signals, the app uses a summary of pulse timings; results may vary with reception.
- **Sub-GHz:** receive-only. The app can use decoded information or a summary of an undecoded burst. Noise, changing signals, or reception differences can affect the result; a burst is not necessarily a unique device.

The game attempts to process signal information in memory rather than save replayable signals. Avoid assuming a short fingerprint provides strong privacy protection. Use devices and tags you have permission to scan. Hardware compatibility and consistent results are not guaranteed for every signal.

## Controls

- **Up / Down:** navigate menus.
- **Left / Right:** change tabs or filters.
- **OK:** select, confirm, or trigger a Demo Mode encounter.
- **Back:** return or cancel a scan.

## Source and feedback

The repository includes the app manifest, source modules, and build assets. The source archive also includes tests, the sprite generator, and previews. Contributions and bug reports are welcome through GitHub Issues.

## License

Signalmon's current repository source is licensed under the GNU General Public License, version 3 only (GPL-3.0-only). See [LICENSE](LICENSE).

Earlier versions previously released under the MIT License remain available under their original terms.
