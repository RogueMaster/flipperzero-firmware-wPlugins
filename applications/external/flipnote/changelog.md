v1.1:
No more eaten files.
- Fixed: last line was lost if the file had no newline at the end
- Fixed: View > First Row wiped a new unsaved file
- Fixed: lines over 127 characters were cut and could break the file on save
- Fixed: deleting rows near the end of a file over 80 lines could drop the last ones
- Fixed: Replace cut everything after line 2000
- Fixed: a full SD card could destroy the file on save
- Fixed: OK and Paste Line did nothing in files over 80 lines
- Fixed: Clear All now clears the whole file and leaves no empty rows
- Fixed: number of the selected row was invisible
- Fixed: rows overlapped each other and the header at 0.25x - 0.75x
- Fixed: extended symbols keyboard was missing from Momentum builds
- The file is only written when you press Save (scrolling used to save by itself)
- Asks about unsaved changes on Exit, New and Open, and before replacing a file in Save As
- Find shows the real number of matching lines
- Lines can be emptied, Replace can delete text
- No line limit, much faster file opening, Windows line endings are kept

v1.0:
First release! Full text editor for Flipper Zero.
- Open / Save / Save As with native file browser
- Virtual buffer for large files (up to 2000 lines, streams from SD card)
- Find with match navigation
- Find and Replace (streams through entire file)
- Copy and Paste line
- Delete Row / Clear All
- Goto Row with number input
- Horizontal scroll, row numbers stay fixed
- 8 zoom levels (0.25x to 2.00x)
- Row numbers toggle
- First Row / Last Row instant jump
- Extended symbol keyboard on Momentum firmware
