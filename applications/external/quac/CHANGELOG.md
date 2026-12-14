## 0.11.0

- Create and edit playlists with Sub-GHz, RFID, infrared, NFC, iButton, Picopass, and pauses. Edits preserve existing comments and duration overrides.
- Convert compatible `.txt` playlists into uniquely named `.qpl` files while keeping the originals.
- Play playlists and their Quac Links once, a set number of times, or indefinitely. The progress view shows the current entry and recent activity. Press Back to stop.
- Support quoted paths and validate playback times. Protect edits with a temporary file and recovery backup. Drafts and conversions support up to 64 entries and 8 KiB.

## 0.10.0

- Added support for Picopass / iClass (.picopass) emulation
- New "Picopass Duration" setting controls how long a Picopass signal is emulated (also used as the playlist default)
- Picopass files can be added to playlists with an optional duration
- Added Picopass icon for the action menu and Import browser

## 0.9.1

- Fixed About screen
- Updated readme

## 0.9.0

- Complete refactor of SubGhz code
- Supports dynamic SubGhz signals with rolling codes
- Auto-detect External SubGhz Antenna and use/prefer if available
- Removed SugGhz External Antenna setting due to new auto-detect feature
- Removed SubGhz Repeat setting, no longer needed (was non-standard)
- Added SubGhz Duration setting for non-RAW signals

## 0.8.0

- Added Import Link Here, which creates Quac Link files
- Scroll long action names

## 0.7.2

- Updated for firmware SDK 1.2

## 0.7.1

- Updated for firmware SDK 1.1.12

## 0.7.0

- Addded support for iButton
- Added IR Import All
- Updated for firmware SDK 1.0.1

## 0.6.3

- Updated for firmware SDK 0.105.0

## 0.6.2

- Fix IR Import bus fault on empty
- Add hint text on Empty group

## 0.6.1

- Several crash fixes when Importing files and Creating groups

## 0.6

- Basic NFC support
- Improved IR file import, prompts for specific IR command
- NFC default duration in Settings

## 0.5

- Basic infrared support
- Action settings: Rename, Delete, Import, Create Group
- Support for Sub-GHz external antenna in Settings
- About screen

## 0.4

- New UI with horizontal/vertical layout support
- Added icons, better header font
- Settings menu to control UI
- RFID duration suppport added to playlists

## 0.3

- Updated to firmware SDK 0.99.1

## 0.2

- Playlist support
- Hidden file/folder support

## 0.1

- First release!
- Supports Sub-GHz and RFID files
- Items can be sorted based on filename prefix
- Item labels are pretty-printed
