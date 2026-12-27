---
description: The terms and actors of F0 Claude Remote, each defined once, as the specs and these pages use them.
---

# Domain

Terms and actors of F0 Claude Remote.
Each says what a thing is;
what F0 Claude Remote does with it is in the specs.

## Actors

User { #user }
:   A person who runs a Claude Code session on the computer with the device in hand.

Developer { #developer }
:   A person who builds, checks or releases F0 Claude Remote from a clone of its repository.

Computer { #computer }
:   A machine that runs Claude Code and takes the device's keys.

Device { #device }
:   The Flipper Zero in the user's hand.

Firmware { #firmware }
:   The device's own software, under which F0 Claude Remote runs.

App { #app }
:   A program the firmware runs from its Apps menu; the app is F0 Claude Remote.

## Buttons

Button { #button }
:   One of the device's Up, Down, Left, Right, OK and Back.

Long press { #long-press }
:   The firmware's signal that a button has stayed down long enough.

Press { #press }
:   A button going down, whether it ends as a tap or a hold.

Tap { #tap }
:   A button released before its long press.

Hold { #hold }
:   A button kept down until its long press.

Gesture { #gesture }
:   Tap or hold, as a layout file names them.

Action { #action }
:   What a tap or a hold is given:
    keys to send, voice, or the next layout.

Voice { #voice }
:   The action that dictates into Claude Code's prompt.

Dictation { #dictation }
:   One run of voice, from its start to its end.

Effort { #effort }
:   Claude Code's level of reasoning, which `/effort` sets.

## Assignments

Layout { #layout }
:   The actions and labels a set of taps and holds is given, under a name.

Built-in layout { #built-in-layout }
:   The layout the app carries in itself, named `Built-in`.

Layout file { #layout-file }
:   A file on the device's SD card written to give one layout.

Layout folder { #layout-folder }
:   The folder on the device's SD card that holds the layout files.

Field { #field }
:   A line of a layout file that has a name and a value.

Opening { #opening }
:   The first three fields of a layout file: its type, its version and its name.

Layout in use { #layout-in-use }
:   The layout whose cells the buttons have at a moment.

Move { #move }
:   A change of the layout in use while the app runs.

Kept file { #kept-file }
:   The layout file whose name the SD card keeps from one launch to the next.

Block { #block }
:   The lines of a layout file written to give one cell.

Key name { #key-name }
:   The word by which a block names one key.

Cell { #cell }
:   A tap's or a hold's place in a layout: its action and its label.

Unassigned { #unassigned }
:   Said of a tap or a hold the layout gives no action.

Label { #label }
:   What a tap or a hold shows on the main screen: a mark, a text or both.

Mark { #mark }
:   A small picture: a label's, the link's or Back's.

Notice { #notice }
:   The screen at launch that names a layout file or a part of one not loaded, and why.

Loaded { #loaded }
:   Said of a layout file that gives a layout, and of a block that gives its cell.

Mistake { #mistake }
:   A departure of a layout file from its form.

## Screens

Main screen { #main-screen }
:   The screen of the status row above the ring.

Status row { #status-row }
:   The line across the top of a screen.

Legend { #legend }
:   `HOLD` and `TAP` in the status row, telling a hold's look from a tap's.

No-link screen { #no-link-screen }
:   The screen that tells of no link and of the switch between Bluetooth and USB.

Stopped screen { #stopped-screen }
:   The screen that tells a wait has ended with no link.

Voice screen { #voice-screen }
:   The screen that tells a dictation is under way.

Voice-cut screen { #voice-cut-screen }
:   The screen that tells a lost link has ended a dictation.

Ring { #ring }
:   Up, Down, Left, Right and OK as the main screen draws them, round OK.

Frame { #frame }
:   What the display shows at one moment.

Plate { #plate }
:   The place of Up, Down, Left, Right or Back on a screen, which its tap and hold share.

Half { #half }
:   A tap's or a hold's share of a button's place on the ring.

Flash { #flash }
:   A moment for which a half stands out on the ring.

Backlight { #backlight }
:   The light of the device's display.

Charge { #charge }
:   The share of the device's battery that is full.

Charging { #charging }
:   Said of the device while a charger fills its battery.

Options { #options }
:   The screen that lists the options.

Option { #option }
:   A setting the user changes on the device, kept on its SD card.

Row { #row }
:   A line of the options: an option with its value, or the layout in use with its name.

Cursor { #cursor }
:   The pointer to one row of the options.

## Keys

Keystroke { #keystroke }
:   One key sent to the computer and released, with Ctrl or alone.

Chord { #chord }
:   Keystrokes Claude Code binds as one shortcut, each after the one before it
    ([Keybindings](https://code.claude.com/docs/en/keybindings#chords)).

Binding block { #binding-block }
:   An entry of `keybindings.json`'s `bindings` array: a context and the keys it binds to actions
    ([Keybindings](https://code.claude.com/docs/en/keybindings)).

Keyboard layout { #keyboard-layout }
:   The computer's choice of the character each key types.

## Link

Link { #link }
:   The connection that carries the device's keys to the computer: Bluetooth or USB.

Wait { #wait }
:   One stretch of time given for the link to come up.

## Dolphin

Dolphin { #dolphin }
:   The firmware's pet on the device, which levels up with XP.

XP { #xp }
:   The firmware's experience points for the dolphin.

Deed { #deed }
:   A piece of work that earns the dolphin XP.
