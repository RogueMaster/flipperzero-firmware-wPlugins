**Sp00kR** is a paranormal investigation toolkit for Flipper Zero that pairs real hardware sensor inputs with an onboard SAM speech synthesizer.

## Key Features
- **Hardware-Driven Spirit Energy:** Reacts to 125 kHz RFID fields, 13.56 MHz NFC fields, Sub-GHz RSSI bursts, and battery temperature drops (COLD!).
- **Four Investigation Modes (SENSE, BOX, VOICE, CFG):**
  - **SENSE:** K-II style arc meter with peak-hold trail and thermal/EMF alerts (**OK** resets baseline, **Up/Down** toggles speech triggers).
  - **BOX:** Sweeps 300, 433, and 868 MHz Sub-GHz bands and locks onto sudden RF spikes (**Up/Down** changes band, **OK** holds sweep).
  - **VOICE:** Direct Q&A spirit communication with SAM speech, reactive skull animation, and scrolling 3-word transcript (**OK** asks a question).
  - **CFG:** Tune SAM pitch, speed, mouth, and throat; pick from 4 themed word banks (465 built-in words), a custom SD dictionary (/ext/apps_data/sp00kr/words.txt, 50 starter words included), **AUTO**, or a **SELECT** bank checklist; and browse or clear saved session logs in-app.

## Documentation & Source
Full controls, custom SD word list formatting, and source code are available on the [Sp00kR GitHub Repository](https://github.com/epvarious/sp00kr).

## Credits
Based on [Spectre](https://github.com/rseufert/spectre) by rseufert and [flipperzero-text2sam](https://github.com/Round-Pi/flipperzero-text2sam) by Round-Pi. Developed by epvarious & Gemini.
