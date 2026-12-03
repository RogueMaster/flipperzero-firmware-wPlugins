This application allows you to plot a chart showing the relationship between amplitude and frequency, detecting nearby signal sources. If there is a nearby source broadcasting a signal at the observed frequency, the graph will go up sharply.

The app has the following controls:

- The OK button adjusts the width of the spectrum.
- A long press of the OK button toggles modulation: DEFAULT uses a resolution bandwidth matched to the zoom, NARROW always uses the narrowest filter (58 kHz) with a more sensitive AGC.
- The Up and Down buttons zoom in and out.
- The Left and Right buttons switch between different frequency bands.

The last detected peak stays on screen (prefixed "Last:" once the signal is gone) until a new peak is found, so short bursts are easy to read after the fact.

The app saves the current view (frequency, spectrum width, modulation and zoom) on exit and restores it on the next launch.
