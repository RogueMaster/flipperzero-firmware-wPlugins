# MIDI Player

A Flipper Zero app that plays Standard MIDI files as retro buzzer music through the built-in speaker.

The speaker is a simple tone buzzer that plays one tone at a time, so this is not a General MIDI synth. The app picks out the notes that matter and plays those.

## Features

- Song browser, plus a bundled demo song.
- Play, pause, replay and skip, with song time and a progress bar.
- **Melody** mode scans the song for its lead channel and follows it. When the lead is silent, other channels fill in.
- **Arpeggio** mode cycles quickly through all held notes for fuller chords.
- Simple instrument styles: pianos and guitars fade, organs and strings sustain.
- Volume and sound mode are remembered.
- MIDI format 0 and 1, best-effort format 2, tempo changes, running status, PPQ and SMPTE timing.

## Controls

| Button | Action |
| --- | --- |
| OK | Pause, play or replay |
| Hold OK | Switch between Melody and Arpeggio |
| Left / Right | Skip 5 seconds |
| Up / Down | Volume |
| Back | Return to the song list |

## Adding songs

Copy `.mid` files to this folder on the SD card. It is created the first time you open the song browser.

```text
/ext/apps_data/midi_player/songs/
```

## Building

Install [uFBT](https://pypi.org/project/ufbt/), then from this directory:

```sh
ufbt          # build dist/midi_player.fap
ufbt launch   # build, install and start it on a connected Flipper
ufbt lint     # check formatting
```

The parser and song logic do not depend on the firmware and have tests that run on a computer:

```sh
gcc -std=c11 -Wall -Wextra -Werror -Isrc src/midi_parser.c test/test_midi_parser.c -o test_parser
./test_parser

gcc -std=c11 -Wall -Wextra -Werror -Isrc src/midi_parser.c src/midi_cache_reader.c src/midi_song.c src/midi_voices.c test/test_midi_song.c -o test_song
./test_song
```

## Code layout

| File | Purpose |
| --- | --- |
| `src/midi_player_app.c` | Menu, song browser, controls and settings |
| `src/midi_player_view.c` | Player screen |
| `src/midi_player.c` | Playback thread: timing, pause and seeking |
| `src/midi_song.c` | Song clock, duration and lead channel selection |
| `src/midi_voices.c` | Held notes and which one to play |
| `src/midi_synth.c` | Speaker output |
| `src/midi_parser.c` | MIDI file parser |
| `src/midi_cache_reader.c` | Read cache for the SD card |
| `tools/make_demo_song.py` | Generates the demo song |

## Limitations

- One note at a time. Drums are not played.
- No soundfonts or external MIDI output.

## License

MIT License. See `LICENSE`. The demo song is an original arrangement of Beethoven's "Ode to Joy", which is in the public domain.
