# Quac! Remote

## QUick ACtion Remote Control for Flipperzero

This app allows you to organize previously recorded signals, of any type, so that you can quickly and easily play them back. No more needing to recall whether that door is Sub-GHz or RFID! Just navigate to that action in **Quac** and press OK to send!

The app does not provide any recording functionality - you can use the existing Flipperzero apps to create the saved files or import from existing files. Quac! provides some basic functionality to manage your files. Or, you can manage the folder structure manually on your SD card on your PC.

* Supported files include: Sub-Ghz (.sub), RFID (.rfid), Infrared (.ir), NFC (.nfc), iButton (.ibtn), and Picopass/iClass (.picopass)

## Features

* Playback of sub-ghz, rfid, IR, NFC, iButton, and Picopass signals
* Easy navigation
* Flexible signal organization
* In-app file management
* Playlist support
* In-app playlist creation with ordered signals and pauses
* Automatic conversion of Sub-Ghz-Playlist-Creator `.txt` playlists
* Flexible naming/sorting, hidden file/folder support
* File linking
* Customizable UI

## Signal playback

The signal files are played back as recorded. During playback/transmit, the LED light will flash blue until the action is complete. For SubGhz (non-RAW), RFID, NFC, iButton, and Picopass signals, they are continuously played back for the durations specified in the Settings.

## Signal Organization

The key to organizing your Quac interface is to organize your **/ext/apps_data/quac** folder structure. The UI is derived directly from the filesystem structure. Every individual file/signal is assigned a button. This is an "action". And every folder/directory is a logical group of more files/folders. Selecting a group in the UI will show you the contents of that folder. There is no limit on the number of actions or folders - nest as deep as you want!

You can organize your files by device type, or by function. For example, you may have a folder of "TV" actions, which correspond to Channel Up, Channel Down, Volume Up, Volume Down, etc. Or you may have a "Work Access" folder, which contains files/actions that correspond to Parking Gate, Garage Door, Lobby Entrance.

The files in a folder can be of mixed types. **This is Quac's main strength!** So continuing with the "Work Access" example, the Parking Gate can be Sub-Ghz and the Garage Door can be RFID.

## Playlists

Hold **Right** on an item and choose **Create Playlist** to add signals and pauses. On a saved `.qpl`, choose **Edit Playlist** to add, move or remove entries and change pauses. Choose **Save Playlist** to keep your changes or **Back** to discard them.

Select a Sub-Ghz-Playlist-Creator `.txt` file through either import option, or press **OK** on one in a Quac folder. Quac converts it to a new `.qpl` and keeps the original. Missing or invalid signals stop conversion. Drafts and converted output support up to 64 entries and 8 KiB. Text imports also have an 8 KiB input limit.

Press **OK** on a playlist or its Quac Link to play it once. Hold **Right** and choose **Repeat Playlist** for **Once**, **Set Count**, or **Infinite**. The count is the total number of playthroughs for that run.

The live screen shows the playlist, highlighted current entry, three latest completed entries, and progress through each pass. Long names scroll. Press **Back** to stop. An active signal finishes first and pauses stop promptly.

Errors found in the playlist will halt playback and vibrate the Flipperzero. Blank lines are ignored.

## Settings

The settings menu will appear as the last item when you are viewing the "root" directory. Within the settings you can control:

* Layout: Switch between Horizontal and Vertical layout
* Show Icons: Toggles display of all icons
* Show Headers: Toggles display of header/folder text at the top, giving you room for one more item on screen!
* SubGhz Duration: Changes the length of time a non-RAW SubGhz signal is transmitted. Can be overridden, per SubGhz file in a Playlist
* RFID Duration: Changes the length of time a RFID signal is transmitted. Can be overridden, per RFID file in a Playlist
* NFC Duration: Changes the length of time a NFC signal is transmitted. Can be overridden, per NFC file in a Playlist
* iButton Duration: Changes the length of time a iButton signal is transmitted. Can be overridden, per iButton file in a Playlist
* Picopass Duration: Changes the length of time a Picopass signal is emulated. Can be overridden, per Picopass file in a Playlist
* IR Ext Ant: Enables / Disables use of external IR antenna
* Show Hidden: Toggles display of files/folders that start with a period.

**More information can be found in the Git repository**
