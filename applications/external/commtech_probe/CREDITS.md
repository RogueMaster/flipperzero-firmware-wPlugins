# Credits

## Who did what
- **banquii:** the idea, the hardware, the chips, every oscilloscope and radio recording, all testing by hand and by ear, and the final say on design.
- **Claudia (Claude Code), by Anthropic:** analyzed the recordings, worked out the data and speech decoding, and wrote the app and tools.
- **Chat (Codex), by OpenAI:** the pictures and animations, made with banquii: the opening podrace, the app's animated screens and PodDash. They're in `app/files/` and `poddash/`, with the code that unpacks them in `app/pod_decode.h`, `app/podracer_art.h` and `app/state_art.h`.

## What this builds on
- **[Reverse Engineering The Star Wars Commtech Reader](https://web.archive.org/web/20161015082153/http://yuu-desu.tumblr.com/post/151670207393/reverse-engineering-the-star-wars-commtech-reader)** by yuu-desu (2016): the first look inside the reader that I found, with its main parts identified.
- **[US patent 6,650,870](https://patents.google.com/patent/US6650870B2/en)** by Innovision: the general idea of how the chip answers the reader.
- **The reader's FCC filing, [N8784151](https://fccid.io/N8784151):** its radio frequency and photos of its circuit board.
- **[TSP50C0x/1x Family Speech Synthesizer Design Manual](https://www.ti.com/lit/ml/spss011d/spss011d.pdf)** by Texas Instruments: the D6 speech format. The number tables in `app/d6_tables.h` and `tools/ti_d6_tables.json` come from it.
- **Robert Bristow-Johnson's Audio EQ Cookbook:** the formula for the sound filter in `app/render.c`.
- **[Flipper Zero firmware](https://github.com/flipperdevices/flipperzero-firmware)** and **[Momentum firmware](https://github.com/Next-Flip/Momentum-Firmware):** the system the app runs on, and the source code that showed how to control the radio chip directly.
- **[ufbt](https://github.com/flipperdevices/flipperzero-ufbt):** builds the app.

Thank you to everyone who made and shared these.
