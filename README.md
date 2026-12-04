# Signal School

Press a button on a Sub-GHz remote and Signal School explains what it sent: which protocol it is, which bits mean what, and why the code can or cannot be copied.

It only listens. The app never transmits and never saves a signal.

## What it shows

Each signal opens a card with these layers. Up and Down move between them.

- Summary: the protocol, the frequency, the number of bits, and whether the code is fixed or rolling.
- Bits: the code split into its parts, such as the remote's ID and the button.
- Pulses: the radio pulses as they arrived, with the bits written under them. Left and Right scroll.
- Why: a short explanation of how this kind of remote works. Left and Right turn the pages.
- Compare: what changed between two presses.

Princeton (fixed code) and KeeLoq (rolling code) have their own explanations. Other protocols that the Flipper can decode get a general one, and signals it does not recognize still show their pulses.

## Be the receiver

Open Menu, then Receiver. The Flipper plays the door that a remote opens. The first press pairs a button, and after that each press opens the door or is refused, with the reason next to it.

Copy plays the last accepted code again on screen, the way a recorded signal would arrive. A fixed code opens the door every time. A rolling code is refused, because it was used already.

This receiver is make-believe. It remembers the last 32 codes it accepted, while a real one decrypts the code and checks a counter. Nothing is transmitted.

## Controls

- Live screen: shows the signal strength and the last signal heard. Left and Right change the frequency (315.00, 433.92 or 868.35 MHz). OK opens the menu.
- Summary: OK marks the signal. Press another button on the remote, or the same one again, and the card shows what changed.
- Receiver: Left unpairs, OK plays the copy. It listens on the frequency chosen on the live screen. The Flipper's light and vibration also tell you the result.
- Back returns to the previous screen.

## No remote at hand?

Open Menu, then Examples. There are two buttons of a light remote and two presses of a gate remote, all with made-up codes. Mark one, open the other, and compare them. The Receiver screen has a made-up light remote and a made-up gate remote too.

## Good to know

- Princeton remotes do not all divide their bits the same way. The app uses the common split of 20 ID bits and 4 button bits, the same as the Flipper's own Sub-GHz app.
- The app does not decrypt rolling codes. It shows the encrypted part as it is.
- It listens with AM650 modulation, which most simple remotes use. FM remotes will not be decoded.
- Hold the remote close if nothing shows up.

Use it only with devices you own or have permission to test.

## Install

Download the file for your firmware from the [releases page](https://github.com/barismert98/flipper-signal-school/releases) and copy it to the apps/Sub-GHz folder on the SD card.

## License

MIT
