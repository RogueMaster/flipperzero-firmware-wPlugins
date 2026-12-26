## 1.2

- Saving a new rolling code no longer risks the saved remote. The app used to delete the file before it wrote the new one. Now a good copy stays on the SD card the whole time. If a save is cut off while the file is being replaced, this app finishes it the next time it sends the file.
- The result says when a new rolling code could not be saved. It used to say nothing.
- Fixed: the app could freeze if the SD card was removed while it was reading a file's settings.
- Fixed: a RAW file cut short because the SD card was removed was counted as sent.
- Fixed: a very big file that is not RAW, such as a damaged one, crashed the Flipper. It now counts as failed.
- Fixed: after a read error, a part of a file could be sent and then saved over the whole one.

## 1.1

- New screens. The keys say what they do, and a cross marks a file that can't be sent.
- A result at the end: how many files were sent and how many failed, over all rounds, and the last one that failed.
- Back stops the sending and returns to the start screen. It used to close the app.
- Prev and Next work while paused. Next used to do nothing until you resumed, and then sent the start of the file it was skipping.
- Hold Left or Right to change the repeats faster, up to 999.
- An empty playlist, or one that can't be read, says so.
- Fixed a freeze when the playlist could no longer be read halfway, for example without the SD card.
- Next pressed just as a file ends no longer skips the file after it.
- Fixed a possible crash when OK was pressed just as a playlist ended.
