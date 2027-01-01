# Flipper Air Mouse

Point your Flipper Zero like a Wii remote. It connects as a normal Bluetooth mouse, so there is nothing to install on the other end.

The code was written by Claude (Anthropic's AI). Idea, wiring and hardware testing by zacharydobbz.

> **Tested on Windows and Android only.** Anything else is at your own luck, and you're free to change the code and fix any issues you find.

**[Download air_mouse.fap](air_mouse.fap)** (v2.8, official firmware 1.5.1, app API 88)

## Features

- Calibrate once per device, then it's saved
- Remembers up to 6 devices, each with its own aim, speed and buttons
- Launch PC apps and shortcuts from the Flipper, and add your own in a text file
- Hold Back for a quick menu: tilt or press a direction for volume, screenshot, app switching and more
- Hold Left and twist for volume, flick to skip tracks
- Extra modes: arrow keys, slides and steering

## What you need

- Flipper Zero on the newest official firmware
- An MPU-6500 board (MPU-9250 and MPU-6050 should also work, not tested)
- Four jumper wires

## Wiring

| Flipper | Sensor |
|---|---|
| Pin 9 (3V3) | VCC |
| Pin 11 (GND) | GND |
| Pin 16 (C0) | SCL |
| Pin 15 (C1) | SDA |

Use 3V3, not 5V. Leave the other sensor pins empty. Fix the sensor firmly to the Flipper, any way round: setup works out which way it faces.

![Wiring diagram](wiring.png)

## Install

1. Copy `air_mouse.fap` to `SD Card/apps/Bluetooth/` with qFlipper or the phone app.
2. On the Flipper, open Apps > Bluetooth > Air Mouse.

## First time

1. Pick your kind of device.
2. Open Bluetooth on that device and tap the name the Flipper shows. On iPhone, also turn on Settings > Accessibility > Touch > AssistiveTouch.
3. If a code shows on both screens, press OK on the Flipper and accept it on the device.
4. Do the aim setup (next section).
5. **Windows only:** "Last step" saves the pairing. If it asks, turn off Bluetooth on the PC, wait for "Saved", then turn it back on.

After that, open the app and pick the device. It joins by itself.

Not pairing? Press Left or Right on the pairing screen to try another way: with a code, without one, or with a PIN.

## Calibration

### Aim setup

This runs by itself the first time you use a device. Sit where you normally would, hold the Flipper with the **charging port toward the screen**, and press OK at each step:

| Step | Point at | What it does |
|---|---|---|
| 1 | Middle of the screen, **held still** for about a second and a half | Measures the sensor's own error, so the pointer doesn't drift |
| 2 | Top left corner | Together with step 3, works out which way the sensor is mounted... |
| 3 | Bottom right corner | ...and how big the screen looks from where you sit |

It's saved for each device, so you don't repeat it every time. If it says "Hold still" in step 1, rest your hand on something. If it says "Try again", redo the two corners and make a clear move between them.

### Recalibrate

Hold Back, let go to open the menu, then choose **Aim again**. Do this when:

- you moved or remounted the sensor
- you sit much closer or farther away, or changed to a different size screen
- the pointer moves the wrong way

If the pointer is just too fast or slow, change **Menu > Speed** (1 to 9) instead.

### Pointer and hand out of step

Like a normal mouse, the Flipper can end up pointing somewhere other than where the pointer is, usually after going past a screen edge. You don't need to recalibrate:

- **Hold Left** to freeze the pointer, move your hand to a comfortable spot, then let go. It's like lifting a mouse off the desk.
- **Line up:** point at the top left corner of the screen, hold Back and press OK. The pointer jumps to that corner and follows you from there. It's set up on iPhone, iPad and Android. For other devices, give it a button in Menu > Buttons.

### Pointer drifts by itself

Put the Flipper down on a table for a couple of seconds. It re-measures the sensor whenever it lies still.

## Using it

### Buttons

| Button | Does |
|---|---|
| OK | Click. Hold and move to drag |
| Up / Down | Scroll. Hold to keep scrolling |
| Left, Right, Back | Depends on the device, see below |
| Hold Left | Freezes the pointer. Twist your wrist for volume, flick left or right to skip tracks |
| Hold Back | Quick menu |

| Device | Left | Right | Back |
|---|---|---|---|
| Windows, Mac | On-screen keyboard | Double click | Right click |
| Android | Home | Recent apps | Back |
| iPhone, iPad | On-screen keyboard | Home | Right click |
| Fire TV, Shield TV (Point mode) | Home | Play / pause | Back |
| Other | Enter | Double click | Right click |

### Quick menu

Hold Back and keep holding. Then press a direction, or tilt toward it and let go of Back. Holding Up or Down keeps changing the volume.

| Device | Up / Down | Left | Right | OK |
|---|---|---|---|---|
| Windows, Mac | Volume | Switch app | Show desktop | Play / pause |
| Android | Volume | Notifications | Screenshot | Line up |
| iPhone, iPad | Volume | Switch app | Screenshot | Line up |
| Fire TV, Shield TV | Volume | Home | Play / pause | Switch between arrows and pointer |
| Other | Volume | Switch app | Back | Play / pause |

### Full menu

Hold Back, then let go without choosing anything.

| Item | What it's for |
|---|---|
| Commands | Your list of apps and shortcuts to launch |
| Mode | Point, Arrows, Slides or Steer |
| Aim again | Redo the aim setup |
| Speed | Pointer speed, 1 to 9 |
| Buttons | Change what each button does |
| Buzz | Vibration: off, faint or light |
| Devices | Back to the device list, to switch or add one |
| Quit | Close the app |

### Modes

Each device remembers its own mode. TVs start in Arrows, the rest in Point.

| Mode | How it works |
|---|---|
| Point | The normal air mouse |
| Arrows | The Flipper's buttons are arrow keys, OK is Enter. Good for TV menus |
| Slides | Right and Left change slides, Up starts the show (F5), Down blacks out the screen. You can still point and click |
| Steer | Tilt like a steering wheel for left and right. Up is gas and Down is brake (arrow keys), OK is Space, Right is Enter, Back is Esc. However you hold it when you start counts as straight |

### Changing buttons

In **Menu > Buttons**, Up and Down pick a button, Left and Right change what it does. The B+ entries are the quick menu. Your own commands are at the end of the choices, so any button can launch an app. Hold OK on an entry to reset it.

### Several devices

It holds up to 6. Each keeps its own pairing, aim, speed, mode and buttons. To switch, go to Menu > Devices and pick another. To delete one, hold OK on it in the list, then also remove the mouse in that device's Bluetooth settings.

### Commands

Open **Menu > Commands**, pick one and press OK. To add your own, edit `SD Card/apps_data/air_mouse_dot/commands.txt`. The app creates it the first time you pick a device. Put one command per line under the device it's for, then pick the device again to load it:

```
[windows]
Bambu Studio = app Bambu Studio
Steam TV = run steam://open/bigpicture
Task manager = keys ctrl+shift+esc
Notes = app Notepad; wait 1500; type hello
```

| Word | Does |
|---|---|
| `app NAME` | Finds an app by name and opens it. On Android phones it stops at the search results, so you tap the app |
| `web ADDRESS` | Opens a page |
| `run THING` | Uses the Windows Run box |
| `type TEXT` | Types it |
| `keys ctrl+alt+x` | Presses keys together |
| `wait 500` | Waits, in milliseconds |
| `press NAME` | `home` `back` `apps` `search` `menu` `lock` `power` `notifications` `screenshot` `desktop` `switch` `keyboard` `play` `next` `prev` `mute` `volup` `voldown` |

Join steps with `;`. Names can be up to 15 letters, steps up to 83, with 24 commands per device. Typing assumes a US keyboard layout.

## Tested so far

**Only Windows and Android are properly tested. Nothing else is.** The other device types are built in and may or may not work:

| Device | Status |
|---|---|
| Windows, Android | Tested, works well |
| iPhone, iPad | Not finished. The pointer slips near screen edges |
| Fire TV, Shield TV, Mac, Other | Not tested |

**Connected, but the pointer doesn't move?** Remove the mouse in the PC's Bluetooth settings, hold OK on the device in the Flipper's list to delete it, then add it again and let the "Last step" finish.

## Change it, fix it

Found a bug, or want it on a device that isn't tested? Go for it: you're free to change the code, fix whatever you find and share your version. Pull requests and issues are welcome.

## Build it yourself

Get the official firmware source, copy `source` to `applications_user/air_mouse_dot`, then run:

```
./fbt fap_air_mouse_dot
```

## License

GPL-3.0, see [LICENSE](LICENSE). No warranty. Check your wiring before you power it.
