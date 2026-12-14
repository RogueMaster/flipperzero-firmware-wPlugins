# Quac! Remote

## Quick Action Remote Control for Flipperzero

Get the latest version:

* [Flipper Lab](https://lab.flipper.net/apps/quac) - recommended
* [Latest builds](https://github.com/rdefeo/quac/releases) - manual install
* Or build yourself with [ufbt](README.md#building)

![build status badge](https://github.com/rdefeo/quac/actions/workflows/build.yml/badge.svg)

This app allows you to organize previously recorded signals, of any type*, so that you can quickly and easily play them back. No more needing to recall whether that door is Sub-GHz or RFID! Just navigate to that action in **Quac!** and press OK to send!

The app does not provide any recording functionality - you must use the existing Flipperzero apps to create the saved files for your action/device. Quac! provides some basic functionality to manage your files. Or, you can manage the folder structure manually on your SD card.

> Supported files include: Sub-Ghz (.sub), RFID (.rfid), Infrared (.ir), NFC (.nfc), iButton (.ibtn), and Picopass/iClass (.picopass)

## Features

* [Playback of rfid, sub-ghz, IR, NFC, iButton, and Picopass signals](README.md#signal-playback)
* [Easy navigation](README.md#navigation--controls)
* [Flexible signal organization](README.md#signal-organization) - utilizing the SDcard filesystem
* [In-app file management](README.md#action-settings) - rename, delete, import, import link
* [Playlist support](README.md#playlists)
* [Flexible naming/sorting, hidden file/folder support](README.md#sorting-and-naming)
* [Customizable UI](README.md#application-settings)

## Screenshots

![top-level view](screenshots/screenshot_1.png)
![group view](screenshots/screenshot_3.png)
![vertical layout](screenshots/screenshot_4_90.png)

## Navigation / Controls

* Pressing `OK` on a folder label will open/navigate to that folder and display it's contents
* Pressing `OK` on a signal will transmit that signal / playlist
* Pressing `Back` will take you up one folder
* Pressing `Up` and `Down` will, you know, select things up and down...
* Long pressing `Right` will open that item's settings: Rename, Delete, Import Here, Create Group, Create Playlist

## Signal playback

On RM, opening a standalone Picopass action starts continuous emulation until you press `Back`. Picopass entries in playlists use the configured or per-entry duration.

The signal files are played back as recorded. During playback/transmit, the LED light will flash blue until the action is complete. RFID, NFC, and iButton actions play for their configured durations. The defaults are 2.5 seconds for RFID and 1 second each for NFC and iButton. Picopass entries in playlists default to 1 second. These defaults can be changed in [application Settings](README.md#application-settings).

SubGhz signals that are dynamic (i.e. have rolling codes / counters) will be re-saved on playback, ensuring the persistence of the new counter values. If an External SubGhz antenna is available, it will be used.

## Signal Organization

The key to organizing your Quac! interface is to organize your `/ext/apps_data/quac` folder structure. The UI is derived directly from the filesystem structure. Every individual file/signal is given a label on screen. And every folder/directory is a logical group of more files/folders. Selecting a group in the UI will show you the contents of that folder. There is no limit on the number of actions or folders - nest as deep as you want!

You can organize your files by device type, or by function. For example, you may have a folder of "TV" actions, which correspond to Channel Up, Channel Down, Volume Up, Volume Down, etc. Or you may have a "Work" folder, which contains files/actions that correspond to Parking Gate, Garage Door, Lobby Entrance.

The files in a folder can be of mixed types. **This is Quac!'s main strength!** So continuing with the "Work Access" example, the Parking Gate can be Sub-Ghz and the Garage Door can be RFID.

Here's an example file layout for the screenshots above:

```text
/ext/apps_data/quac
  /00_Work
    00_ParkingGate.sub
    01_Garage_door.rfid
    02_Office.rfid
  01_Front_Door.rfid
  /02_Jam_Lists
     00_Gate_Spam.qpl
     01_TVs_OFF.qpl
     02_my_Playlist.qpl
```

## Action Settings

Long pressing the `Right` button will launch a settings menu for the currently selected action. This provides the following options:

* **Rename**: Allows you to rename the selected item. Useful for changing sorting order. The file extension is preserved on signal files. **Note: folder renaming is broken right now**
* **Delete**: Deletes files and folders - folders must be empty
* **Import Here**: Launches file browser to let you select a signal file from anywhere on the SDcard and then copies it to the current folder.
  * Selecting a `.txt` playlist automatically converts it to a `.qpl` in the current folder, keeping the original text file.
  * When importing an IR file, you are prompted to select which IR command to import. This individual command is imported as it's own `.ir` file into the current location. You can also select `* IMPORT ALL *` to, well, import all commands.
  * If an Import fails, the Flipperzero will flash red and buzz - this may be caused by a duplicate filename (i.e. that file/IR command already exists in the current folder) or the target file can not be read.
* **Import Link Here**: Similar to Import Here, but instead of copying the file, it will generate a Quac Link file (`.ql`) which contains the path of the selected file. This acts like a symbolic link on linux or other operating systems.
  * This feature is most useful for dynamic subghz files. Each transmission/playback of those subghz files can result in an incremented counter/value within the signal file. By referring to a single "source of truth" for that signal, then no matter which app is playing back this signal, the original will have its counter updated accordingly. If, instead, you imported the file directly (i.e. copied), then the counters within that file would get out of sync with the original and it will eventually stop working.
  * At this time, you can not create a link to an IR file, as this would need to also include a reference to the specific signal within the target file.
  * You can not create a link to a Quac Link file.
* **Create Group**: Prompts for the name of a new folder that will be created at that point in the folder structure.
* **Create Playlist**: Opens a playlist builder and saves a new `.qpl` in the folder you are currently viewing.
* **Edit Playlist**: Available on saved `.qpl` files. Opens the same builder with the existing entries and saves changes to that file.
* **Repeat Playlist**: Available on `.qpl` files and their Quac Links. Choose **Once**, **Set Count**, or **Infinite** for the current playback.

## Playlists

### Create or edit on the Flipper

1. Hold `Right` on an item or on `<Empty, Hold Right>` and choose **Create Playlist**. To edit an existing `.qpl`, hold `Right` on it and choose **Edit Playlist**.
2. Choose **Add Signal** for a `.sub`, `.rfid`, `.ir`, `.nfc`, `.ibtn`, or `.picopass` file. You can add the same signal more than once. Use **Add Pause** for a delay in milliseconds.
3. Select an entry to move it up or down, remove it, or change a pause.
4. Choose **Save Playlist**. Give a new playlist a unique name. Quac adds the `.qpl` extension and saves it in the current folder.

`Back` from the keyboard or browser keeps the draft. Leaving the builder with unsaved changes asks for confirmation. Edits preserve comments, blank lines, relative paths, and duration overrides. An unchanged playlist is never rewritten. Edit the original `.qpl` file to change a linked playlist.

Quac writes edits to a temporary file and keeps the original in a hidden `.quac_edit*.bak` backup until the replacement succeeds. If saving fails, you can retry. If the SD card prevents restoring the original, the error identifies the recovery backup.

Drafts can contain up to 64 entries and 8 KiB, including line endings. Blank lines and comments count toward the limit. Oversized drafts are rejected without changing the file.

The builder stores absolute paths. Keep the original signals in place so changes and rolling counters stay with those files. An IR entry plays the first command in the file. To choose another, use **Import Here** to import that command first. You cannot add nested playlists or Quac Links.

### Play and repeat

Press `OK` on a playlist or its Quac Link to play it once. Hold `Right` and choose **Repeat Playlist** for **Once**, **Set Count**, or **Infinite**. The count is the total number of playthroughs (1 to 4,294,967,295) and applies only to that run.

The live screen highlights the current file or pause above the three latest completed entries. Long names scroll. The counter and bar show progress through the current pass, including pauses. Press `Back` to stop. Pauses stop promptly and an active signal finishes first.

### Import a text playlist

Select a [Sub-Ghz-Playlist-Creator](https://github.com/coolerUA/Sub-Ghz-Playlist-Creator) `.txt` file through **Import Here** or **Import Link Here**, or press `OK` on one in a Quac folder. Both import options convert the file. Quac keeps the original, saves `Example.qpl` in the current folder, and adds a number if needed (e.g. `Example1.qpl`). Conversion does not start playback.

The converter accepts `sub: /ext/subghz/Signal.sub` entries, plain or quoted `.sub` paths, spaces, comments, blank lines, and Windows line endings. Relative paths start in the text file's folder. Invalid or missing signals stop conversion and show the line number. The source must fit in 8 KiB and the converted output must fit the builder limits.

### Write a .qpl file by hand

Quac streams existing playlists in order, including files larger than the builder limits. Each action line can contain up to 8 KiB.

* Use one signal path per line, absolute or relative to the playlist's folder. Quote paths containing spaces, e.g. `"/ext/subghz/Living Room.sub"`.
* Add an optional duration in milliseconds after a Sub-GHz, RFID, NFC, iButton, or Picopass path. It overrides the app setting for that entry only.
* Use `pause <ms>` for a positive delay in milliseconds. Use whole numbers for all times.
* Blank lines and comments starting with `#` are ignored.

A playlist error stops playback and vibrates the Flipper.

Here's an example playlist called `/ext/apps_data/quac/arrive_home.qpl`:

```text
# Home arrival playlist

.exterior_light_on.sub
.side_door_unlock.sub

pause 2500

/ext/apps_data/quac/03_Stereo/00_On.sub
/ext/apps_data/quac/06_Lights/Disco_Ball.sub

Lava_Lamp.rfid 4000
Neon_Strobe.nfc
Front_Gate.picopass 3000
```

The first two `.sub` files live in the `/ext/apps_data/quac` folder, which is where `arrive_home.qpl` is located, and they will not show up in any UI screen since they are hidden (they start with a `.`). Next, we pause the playlist for 2.5 sec. The next two files live elsewhere, but can still be referenced by the playlist since they are specified via absolute path. For the remaining three signals: the RFID signal is transmitted for 4000ms, instead of the duration listed in Quac! Settings, followed by an NFC signal which is transmitted for the default duration, and a Picopass signal emulated for 3000ms.

## Sorting and Naming

The list view UI is based on the sorted file and folder order. This is enforced by sorting the actual filenames. When there are cases where you need to create a specific order, you can prepend the file and folder names with `XX_` where `X` is a digit between 0-9. This will let you place an action called `On` before `Off`, even though when sorted alphabeticaly, `Off` would come before `On`. Therefore, you would name your files `00_On.rfid` and `01_Off.rfid`. But that looks ugly! When the files and folders are rendered for display, any `XX_` prefix will be stripped. All underscores will be replaced with spaces. Extensions will be stripped. Casing is preserved. Additionally, all files and folders that begin with a `.` will be ignored when drawing the UI - these are "hidden" files. However, they can still be referenced in playlists. This keeps the UI uncluttered.

## Application Settings

![Settings menu](screenshots/screenshot_2.png)

The settings menu will appear as the last item when you are viewing the "root" (top level) directory. Within the settings you can control:

* Layout: Switch between Horizontal and Vertical layout
* Show Icons: Toggles display of all icons
* Show Headers: Toggles display of header/folder text at the top, giving you room for one more item on screen!
* SubGhz Duration: Changes the length of time a non-RAW SubGhz signal is trasmitted. This allows for repeated transmissions during the interval. Within playlists, this can be overridden per `.sub` file.
* RFID Duration: Changes the length of time a RFID signal is transmitted. Within playlists, this can be overridden per `.rfid` file.
* NFC Duration: Changes the length of time a NFC signal is transmitted. Within playlists, this can be overridden per `.nfc` file.
* iButton Duration: Changes the length of time a iButton signal is transmitted. Within playlists, this can be overridden per `.ibtn` file.
* Picopass Duration: Changes the length of time a Picopass signal is emulated. Within playlists, this can be overridden per `.picopass` file.
* IR Ext Ant: Whether to use the external device for IR signals. If enabled, but no external IR device is attached to TX, then the internal IR device will be used.
* Show Hidden: Will display files and folders that start with a period (`.`)
* About: Application info and version

## Troubleshooting

For some errors, Quac! will show an error message on screen. In other cases, it may simply flash the LED red and vibrate. To get more information on what may be happening, it is helpful to connect your Flipperzero to your computer and view the logs. Quac! will print useful information and error information to the log file as it performs its actions. The handy `ufbt cli` command, followed by `log` will show all log statements in real time, and can be very useful if you need to report an error. Check out the [ufbt](https://github.com/flipperdevices/flipperzero-ufbt) page for more information.

## On deck

* suggestions??

## Building

Run `./fbt fap_quac` from the RM firmware root to build Quac.

<a href="https://www.buymeacoffee.com/rdefeo" target="_blank"><img src="https://cdn.buymeacoffee.com/buttons/v2/default-yellow.png" alt="Buy Me A Coffee" style="height: 60px !important;width: 217px !important;" ></a>
