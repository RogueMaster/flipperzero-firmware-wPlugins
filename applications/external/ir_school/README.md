# IR School

Point a TV remote at your Flipper, press a button, and IR School explains what the remote sent: which protocol it is, which bits are the address and which are the command, what the light pulses look like, and why it works that way.

It only listens. The app never transmits, never saves a signal and does not touch the SD card.

## Listen

Open Listen and point a remote at the top of the Flipper, where its infrared window is. Press a button and a card opens. Keep pressing buttons and the card follows. Back returns to the Listen screen, which shows the last signal heard; OK opens its card again.

## The card

Each signal opens a card with these layers. Up and Down move between them, Left and Right move inside one.

- Summary: the protocol, the address and the command in hex, and how many repeats came while the button was held. A Sony remote sends every press three times, so a Sony press counts as held only from the fourth frame on.
- Bits: the frame as it went out, split into its parts, such as the address, the command and their inverted copies. Left and Right highlight one part at a time with its value.
- Pulses: the light pulses as they arrived, the header first, with each bit written under its pulses. At the bottom: what a 0 and a 1 look like for this protocol, and a 1 ms scale. Left and Right scroll.
- Why: short lessons on how this protocol works. Left and Right turn the pages.
- Compare: what changed between two presses.

OK on any layer marks the signal. Press another button on the remote, or the same one again, and the card adds the Compare layer: same address or not, which parts changed, in one sentence. When both presses use the same protocol, the card jumps straight to it.

Signals that no protocol matches are still shown. IR School reads their bits from the pulses alone: it finds the header, decides whether the gaps or the flashes carry the bits, and shows the bytes in hex. Air conditioner remotes often land here, because they send their whole state on every press.

## Fake TV

The Flipper plays a TV, so you can see what the receiving side does with address, command and repeats.

1. Pair: press any button on your remote. The TV keeps its protocol and address. A signal it cannot read cannot pair.
2. Teach: the TV asks for Power, Volume +, Volume -, Channel + and Channel -, in that order. Press each one on your remote. Right skips a button. A button already taught is refused.
3. Watch: the TV shows its channel (1 to 99) and a volume bar (0 to 20), and says what it did with each press. A remote with another address is ignored. Holding Volume keeps stepping, while Channel and Power act once per press, because a held button sends repeat codes instead of the command. When the TV is off, only Power works.

No remote at hand? The Flipper's own buttons work a made-up TV remote and a made-up soundbar remote:

- Left and Right choose the remote. While teaching, Right skips the button instead, and Left switches the remote.
- Up and Down choose its button. While teaching, it follows the button the TV asks for.
- OK presses the button. Holding OK holds it, which sends three repeat codes.
- Holding Back unpairs the TV. Back leaves.

Try pairing with the TV remote and then pressing the soundbar remote: same buttons, other address, and the TV ignores it.

## Examples

Open Examples for made-up presses: two buttons of a TV remote, a Sony-style press, a held button and an air conditioner frame. They go through the same decoder as a live signal. Mark one, open another, and compare them.

## Controls

- Menu: Listen, Fake TV, Examples, About.
- Listen: OK opens the card of the last signal. Back returns to the menu.
- Card: Up and Down change the layer, Left and Right move inside it, OK marks the signal. Back returns.
- Fake TV: see above.

The Flipper's light and vibration also tell you when a signal arrives and whether the TV accepted it.

## Good to know

- IR School uses the Flipper's own decoders, so it knows the same protocols as the Infrared app: NEC and its variants, Samsung, Sony SIRC, RC5, RC6, RCA, Pioneer and Kaseikyo.
- RC5 and RC6 carry a toggle bit that the Flipper does not report. The Bits layer shows it as a question mark.
- If IR is busy, close other apps that use infrared and try again.

Use it only with devices you own or have permission to test.

## License

MIT
