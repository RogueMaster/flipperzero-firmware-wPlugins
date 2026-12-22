# Toccata

Johann Sebastian Bach's Toccata and Fugue in D minor, BWV 565, played on the Flipper Zero speaker.

The app plays the whole work: the Toccata, the Fugue and the Coda. A polyphonic organ synth sounds stored chords together, doubles the opening statements at the lower octave, and holds the bar 2 D pedal. The screen shows the current section (Toccata, Fugue or Coda), the elapsed time, the tempo, the volume and a progress bar. The status LED changes color with the top pitch being played, from warm red for low notes to blue for high notes.

## Features

- The full BWV 565 from the public-domain Bach-Gesellschaft score, with stacked chords
- Polyphonic PCM organ synth with a principal-style multi-rank timbre
- Soft attack and release envelopes, with no mid-note timer resets
- Lower-octave doubling on the opening statements and a sustained bar 2 D pedal
- Phrasing matched to an organ performance, with breaths at the main cadences
- Per-pitch loudness compensation, so notes sound even across the speaker's range
- Crisp articulation between repeated and stepwise notes
- A light organ tremulant on long held notes
- Adjustable tempo and volume

## Controls

- OK: pause or resume
- Up or Down (short press): volume up or down, from 20% to 100%
- Up or Down (hold): tempo up or down by 5 BPM, from 50 to 150 BPM
- Left or Right: jump back or forward 5 seconds
- Back: exit

The tempo starts at 50 BPM, which is the pace of the built-in score.

## Credits

Score: Bach-Gesellschaft Ausgabe (1867), via the public-domain Mutopia Project typeset, piece 1780.

## License

MIT. See LICENSE.
