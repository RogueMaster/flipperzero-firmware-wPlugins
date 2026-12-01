# Changelog

## v0.7

- Remove the built-in sample text; pick any .txt file from apps_data/ham_text with a file browser (Back opens it; Back again exits; OK only starts/pauses).
- Remember the chosen file and show its name on the main screen.
- Stream long text files from the SD card with a buffer sized from the free memory.
- Flatten typographic punctuation to plain ASCII and ignore blank or unreadable text safely.
- Show a text-file icon in the file picker.
- Type the file's line breaks as Enter so sentences and paragraphs keep their layout; the new line_breaks setting also offers joining wrapped lines into paragraphs or typing one long line.
- Add the unicode_input setting to type Japanese, Korean and any other Unicode text through the host's Unicode hex input (Windows, Linux or macOS).
- Use the app data folder apps_data/ham_text (matching the new app id ham_text); move text files from apps_data/ham there.
- Never click by default (new allow_clicks=1 setting opts in); when enabled, clicks only happen near the pointer's starting position (returning there first when needed).

## v0.6

- Preserve previous settings when saving fails and recover interrupted profile updates.
- Keep button callbacks nonblocking and handle Back independently of queued input.
- Include the MIT license notice in the catalog source bundle.
- Prepare the first catalog submission with an MIT license, app description, and screenshots.
- Exclude screenshot capture modes from normal builds; keep an explicit developer build flag.

## v0.5

- Add the animated ham icon to the main screen.
- Add duration presets and unlimited sessions, with saved duration settings.
- Count elapsed time in unlimited mode and exclude paused time.

## v0.4

- Favor quick nearby mouse moves, with occasional medium jumps and larger sweeps.
- Keep fast typing bursts and coordinated reading, movement, and editing episodes.

## v0.3

- Increase mouse movement range and speed.
- Add the ham menu icon.

## v0.2

- Tune typing to 100-130 words per minute.
- Add a longer tail of typing bursts and grouped mouse movements.

## v0.1

- Add coordinated USB keyboard and mouse activity with an activity control, pause, and stop.
