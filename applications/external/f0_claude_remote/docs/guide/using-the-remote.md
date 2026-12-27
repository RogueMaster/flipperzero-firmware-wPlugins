---
description: What each button does in Claude Code, how the device confirms it, each screen, and the dolphin's XP.
---

# Using the app

## Buttons

The device is a keyboard, over Bluetooth or [USB](usb.md),
so a press acts on whatever the computer has focused,
meant to be a Claude Code session.
Each button takes a [tap](../domain.md#tap) and a [hold](../domain.md#hold).
The [built-in layout](../domain.md#built-in-layout) gives them these keys,
and [Button layouts](layouts.md) gives them others:

| Button | Sends | In Claude Code |
|---|---|---|
| OK, tap | Enter | Sends the prompt, or picks a menu's option |
| OK, hold | Ctrl+Q, held until the release | Dictates into the prompt, sending nothing |
| Up, tap | Up arrow | Recalls the previous message, or moves up a menu |
| Down, tap | Down arrow | Recalls the next message, or moves down a menu |
| Left, tap | Left arrow | Lowers the `/effort` slider a level, or moves to a dialog's previous tab |
| Right, tap | Right arrow | Raises the `/effort` slider a level, moves to a dialog's next tab, or takes a suggested prompt |
| Right, hold | Esc | Stops the turn |
| Up, hold | Ctrl+X, Ctrl+F | Sets effort to `high` |
| Down, hold | Ctrl+X, Ctrl+X | Sets effort to `max` |
| Left, hold | Ctrl+X, Ctrl+L | Runs `/clear` |
| Back, tap | Nothing | Opens the options on the device |
| Back, hold | Nothing | Exits the app on the device |

A hold acts once, however long the button stays down.
On an empty prompt the left arrow sends the session to the background and opens agent view:
Esc returns, and `leftArrowOpensAgents` in `/config` turns that off.

Effort and `/clear` keep the prompt's draft.
Effort `high` is saved as the default for new sessions, and `max` lasts the session.
`/clear` during a turn runs when the turn ends.
A stray `/clear` costs one `/resume`,
which lists the previous conversation.

## Confirmation

Each time a tap or a hold sends keys, the device buzzes once,
and that [half](../domain.md#half) of the [ring](../domain.md#ring) flashes:
400 ms, or 100 ms where it sends one arrow, PageUp or PageDown alone.
The [status row](../domain.md#status-row) then reads `Sent:` and the button's label in place of the layout's name,
`Built-in` for the built-in one,
for 3 s or until the next action.
As [dictation](../domain.md#dictation) starts, the device buzzes once too,
and `Listening` takes the screen in place of a flash.
Stopping dictation, opening another layout, exiting the app, switching the link and a tap on Back do not buzz.
With Vibration `Off` in the options nothing buzzes, and the screen alone confirms.
The device silences the buzz too,
with Vibro `OFF` in Settings → LCD and Notifications
or after `Mute` in the menu Up opens on its desktop.
The buzz means sent, not applied:
with another window focused it comes all the same.

## Screens

![The main screen](../assets/screenshot/main.png)

**The [main screen](../domain.md#main-screen)** shows the link above a ring of the buttons.
An action taken by a tap stands in a thin outline,
and one taken by a hold white on black,
as the [legend](../domain.md#legend) `HOLD` and `TAP` in the status row says.
The first press there takes the legend away until the app exits,
and the battery stands in its place as the device's status bar draws it, the lightning included.

![The options](../assets/screenshot/options-bt.png)

**[`Options`](../domain.md#options)** open with a tap on Back from the main screen, where two sliders end Back's plate.
`Vibration` and `Backlight` are `On` until they are changed;
while a layout file gives the buttons, `Layout` leads them, as [Button layouts](layouts.md#from-the-options) tells.
A tap on Down moves the outline to the next row and Up to the one before, round the ends,
and a tap on Right gives the outlined option its next value and Left the one before, at once, without a buzz.
With Vibration `Off` no action buzzes, and each still acts and shows on the screen.
With Backlight `Auto` the screen goes dark by the device's Backlight Time,
and a press then lights it and acts as well.
A change is saved on the SD card at once, and the next launch opens with it.
A tap on Back returns to the main screen, holding it exits the app,
and OK and every other hold do nothing there.
A lost link shows its mark in the status row and leaves the options open,
and a tap on Back then shows `No link`.

![Listening](../assets/screenshot/voice-bt.png)

**[`Listening`](../domain.md#voice-screen)**, white on black, shows while the button that dictates is held, OK in the built-in layout.
It names that button, by its arrow where it is not OK,
and dictation stops when that button is released.
No other button acts then, Back's hold included.

![No link on Bluetooth](../assets/screenshot/no-link-bt.png)
![No link on USB](../assets/screenshot/no-link-usb.png)

**[`No link`](../domain.md#no-link-screen)**, with `Reconnecting...` and `Keys are not sent`,
shows while the computer holds no [link](../domain.md#link),
with `Connect the cable` in place of `Reconnecting...` on USB.
`Switch to` and a mark, white on black, show Right's hold,
as `HOLD` in the status row says:
it takes [USB](usb.md) from Bluetooth, and returns to Bluetooth from USB.
Holding Back exits the app.
Every other press does nothing, with no buzz and no flash.

![Voice stopped](../assets/screenshot/voice-cut-bt.png)

**[`Voice stopped: release OK`](../domain.md#voice-cut-screen)** shows when the link drops during dictation,
with the button's arrow in place of `OK` where another button dictates.
The recording stops, and the words said before the drop stay in the prompt.
Dictation starts again only once the button is released and held again with the link up.

![Reconnect stopped](../assets/screenshot/stopped-bt.png)

**[`Reconnect stopped`](../domain.md#stopped-screen)**, with `Any button: retry`, shows after a minute with no link,
counted from the launch, the drop or Right's hold, with the backlight off.
The computer can no longer reach the device.
Any button but Back lights the screen and returns to `No link` for another minute,
sending nothing, with no buzz and no flash.
Back exits the app at once, on its press.

![A layout file not loaded](../assets/screenshot/notice.png)

**`Layout not loaded`** or **`Block not loaded`** shows at launch, before any other screen,
when a layout file has a mistake, and names it as [Mistakes](layouts.md#mistakes) tells.
A tap of OK goes on to the main screen, or to `No link` while there is none.
Holding Back exits the app, and every other press does nothing.
The [notice](../domain.md#notice) stays when the link comes up or drops.
After a minute with no link `Reconnect stopped` takes its place,
and the notice comes back only at the next launch.

## The dolphin

The work feeds the device's [dolphin](../domain.md#dolphin), by firmware 1.5.1:

| Deed | XP |
|---|---|
| A dictation, as voice starts | 1 |
| A `/clear` | 10 |
| A launch from the Apps menu, paid by the firmware | 2 |

The firmware gives the Flipper Apps Catalog's apps 20 XP a day together, games included,
and the day turns at 05:00 by the device's clock.
Once the 20 XP are spent, the app earns nothing until then.
A launch by `mise run launch` earns nothing.
The app's screen shows no XP: Passport shows the mood and the level.
