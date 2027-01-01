# NLP-BUS Analyzer

Passive digital monitor for the open-source NLP-BUS microcontroller project. Observe the shared 3.3 V data line using Flipper Zero GPIO input and view decoded NLP-BUS frames, CRC statistics, digital pulse traces and time/temperature from the network RTC.

## Connection

- Connect the authorized 3.3 V NLP-BUS data line to pin 2 (PA7), and connect GND to GND.
- Do not connect any power pin. The app does not transmit on the bus.
- SD logging stores validated frames locally during reception. Use only a bus you own or are authorized to observe.

Choose automatic rate detection or 12, 24, 36 and 48 kbit/s. Automatic mode begins at 48 kbit/s. The four views show network RTC, received frames, pulses and diagnostics. The pages rotate every eight seconds during reception; short Down advances and long Down holds or resumes page rotation without interrupting capture. The backlight stays on until the app exits. Earlier Analyzer versions were physically validated at 12 and 48 kbit/s on the NLP-BUS prototype. V1.7 adds automatic screen rotation. The other rates are options, not independently validated. Stop-bit rejections during automatic rate acquisition do not establish bus failures. This is a digital trace, not an analog oscilloscope.

[Project source and technical report](https://github.com/DolceVii/From-Prompt-to-Silicon)

Created by Georgios Kourtidis.
