---
description: The three layers of the source, each file's one task, and the files a press passes through.
---

# Architecture

## Layers

| Folder | Layer | Includes from |
|---|---|---|
| `src/core/` | The rules, with no Flipper header, tested on the Mac | Its own folder |
| `src/ui/` | Draws the state it is handed | Its own folder and the core |
| `src/platform/` | What exists only in the firmware | Every folder |

An include points down the layers only, relative to its file, as `"../core/action.h"`.
The core names what it needs, as the keys of `transport_key.h`,
and the platform supplies it, as `transport_hid.c` does.

## Files

| File | Its one task |
|---|---|
| `src/core/action.h` | Names the app's actions |
| `src/core/mode.h` | Names the app's modes |
| `src/core/overlay.h` | Names what stands over a mode |
| `src/core/link.h` | Names the app's links |
| `src/core/option.h` | Names the app's options |
| `src/core/unassigned_look.h` | Names the looks an unassigned half takes |
| `src/core/option_toggle.h` | Names the values of an option that is on or off |
| `src/core/option_list.h` | Names what a list of options holds |
| `src/core/option_list_builtin.h`, `src/core/option_list_builtin.c` | Holds the built-in lists of options |
| `src/core/option_choice.h`, `src/core/option_choice.c` | Steps the options' cursor, or the row under it, by an arrow's tap |
| `src/core/button.h` | Names the device's buttons |
| `src/core/transport_key.h` | Names the keys the core can send |
| `src/core/key_sequence.h` | Names the keys a tap or a hold sends, in their order |
| `src/core/layout.h` | Names what a layout holds |
| `src/core/layout_builtin.h`, `src/core/layout_builtin.c` | Holds the built-in layout |
| `src/core/layout_cell.h`, `src/core/layout_cell.c` | Says whether a layout assigns a tap or a hold |
| `src/core/layout_source.h` | Names what the core needs of a layout file |
| `src/core/layout_reader.h`, `src/core/layout_reader.c` | Builds a layout from a layout file's fields |
| `src/core/layout_reader_pair.h`, `src/core/layout_reader_pair.c` | Keeps the last layout read while the next file is tried |
| `src/core/layout_vocabulary.h`, `src/core/layout_vocabulary.c` | Matches a field's value against the words a layout file of the buttons allows |
| `src/core/layout_rejection.h` | Names why the core rejects a layout file or a block of one |
| `src/core/layout_folder_name.h` | Names the size of a layout file's name |
| `src/core/layout_folder.h` | Names what the core needs of the folder of layout files |
| `src/core/layout_notice.h`, `src/core/layout_notice.c` | Names what the launch tells of a layout file, if any |
| `src/core/layout_choice.h`, `src/core/layout_choice.c` | Chooses which of the folder's layouts of the buttons the app uses |
| `src/core/keymap.h`, `src/core/keymap.c` | Maps a button event, a link change or the wait's end to an action, given the mode with what stands over it, by its layout |
| `src/core/feedback.h`, `src/core/feedback.c` | Says how an action confirms itself |
| `src/core/deed.h`, `src/core/deed.c` | Says which deed an action earns |
| `src/core/display.h`, `src/core/display.c` | Says what light a mode gives the display, given Backlight |
| `src/core/charge.h`, `src/core/charge.c` | Says how many of the battery's cells a charge fills |
| `src/core/charging.h`, `src/core/charging.c` | Says whether the device charges, as the firmware's status bar counts it |
| `src/core/scrollbar.h`, `src/core/scrollbar.c` | Places a scrollbar's thumb on its track |
| `src/core/plate_fit.h`, `src/core/plate_fit.c` | Shares a plate between its two labels |
| `src/core/actions.h`, `src/core/actions.c` | Turns an action, with its keys, into calls on the transport |
| `src/core/transport.h` | Names what the core needs of a link |
| `src/ui/view_state.h` | Names what a frame shows |
| `src/ui/view.h`, `src/ui/view.c` | Draws the frame a state names |
| `src/ui/view_status_row.h`, `src/ui/view_status_row.c` | Draws a board's status row |
| `src/ui/view_voice.h`, `src/ui/view_voice.c` | Draws the voice board |
| `src/ui/view_voice_button.h`, `src/ui/view_voice_button.c` | Draws the hint naming the button that holds voice |
| `src/ui/view_no_link.h`, `src/ui/view_no_link.c` | Draws what a board seeking the link shows under its status row |
| `src/ui/view_stopped.h`, `src/ui/view_stopped.c` | Draws what the stopped board shows under its status row |
| `src/ui/view_main.h`, `src/ui/view_main.c` | Draws what only the main board shows |
| `src/ui/view_ok_button.h`, `src/ui/view_ok_button.c` | Draws OK's button, halved on its diagonal |
| `src/ui/view_battery.h`, `src/ui/view_battery.c` | Draws the battery as the firmware's status bar does |
| `src/ui/view_ring_plate.h`, `src/ui/view_ring_plate.c` | Draws one of the ring's plates, halved by its labels' widths |
| `src/ui/view_options.h`, `src/ui/view_options.c` | Draws the options board's controls |
| `src/ui/view_notice.h`, `src/ui/view_notice.c` | Draws the launch's notice |
| `src/ui/view_plate.h`, `src/ui/view_plate.c` | Draws the parts of a plate |
| `src/ui/view_unassigned.h`, `src/ui/view_unassigned.c` | Draws what an unassigned half shows |
| `src/ui/view_label.h`, `src/ui/view_label.c` | Lays a label out on a line of the small font |
| `src/ui/view_mark.h`, `src/ui/view_mark.c` | Gives a label's mark its picture |
| `src/ui/view_line.h`, `src/ui/view_line.c` | Places a picture or a text on a line of the small font |
| `src/ui/view_fit.h`, `src/ui/view_fit.c` | Cuts a text to a width |
| `src/ui/view_point.h`, `src/ui/view_point.c` | Draws a picture or a text at a position, or moves it |
| `src/ui/view_rectangle.h`, `src/ui/view_rectangle.c` | Draws a rectangle, or places a shape by it |
| `src/ui/view_segment.h`, `src/ui/view_segment.c` | Draws a line segment |
| `src/ui/view_screen.h`, `src/ui/view_screen.c` | Names the display's rectangle |
| `src/platform/main.c` | Hands the firmware's entry point to `app` |
| `src/platform/app.h`, `src/platform/app.c` | Runs the app's event loop |
| `src/platform/backlight.h`, `src/platform/backlight.c` | Gives the display the light asked for |
| `src/platform/battery.h`, `src/platform/battery.c` | Reports the battery as the firmware measures it |
| `src/platform/keymap_input.h`, `src/platform/keymap_input.c` | Translates a firmware event for the keymap |
| `src/platform/layout_folder_card.h`, `src/platform/layout_folder_card.c` | Reads the SD card's folder of layout files |
| `src/platform/layout_source_file.h`, `src/platform/layout_source_file.c` | Hands the core a layout file's fields |
| `src/platform/options_file.h`, `src/platform/options_file.c` | Keeps what the user chose on the SD card |
| `src/platform/screen.h`, `src/platform/screen.c` | Keeps what the display shows |
| `src/platform/transport_hid.h`, `src/platform/transport_hid.c` | Routes the core's keys to the link in use |
| `src/platform/transport_link.h` | Names what `transport_hid.c` needs of a link |
| `src/platform/transport_bluetooth.h`, `src/platform/transport_bluetooth.c` | Is the computer's Bluetooth keyboard for its own life |
| `src/platform/transport_usb.h`, `src/platform/transport_usb.c` | Is the computer's USB keyboard for its own life |

## A press's path

1. `screen.c`, on the GUI thread: the view port's input callback puts the `InputEvent` on the input queue.
2. `app.c`, on the event loop's thread: takes the event off the input queue.
3. `keymap_input.c`: translates the firmware's key and type into the keymap's own.
4. `keymap.c`: answers the action the layout gives the tap or hold, with the cell it comes from, given the mode with what stands over it, and moves them;
   on the options, it hands an arrow's tap to `option_choice.c`, which moves the cursor or the value under it,
   and answers Left or Right on `Layout`'s row with the action that asks for the next layout or the one before, with no cell.
5. `actions.c`: sends that cell's keys, each down and up, through `transport.h`.
6. `transport_hid.c`: turns each key into its code, for the link in use.
7. `transport_bluetooth.c` or `transport_usb.c`: puts the code into the link's report.

Before step 5, `app.c` writes the layout, the mode, what stands over it, the button whose hold started voice,
the link, the other link and the legend `keymap.c` holds,
and the list of options, each option, the cursor and the first row shown `option_choice.c` holds,
into the `ViewState` `screen.c` shows and sets it whole,
hands `options_file.c` each option, which writes the options to the SD card unless it is the one held,
then `transport_hid.c` that link, which switches to it unless it is the one in use.
After step 7, it hands the firmware's dolphin the deed `deed.c` names,
buzzes as `feedback.c` says of the action and Vibration,
asks `layout_choice.c` of the action,
has `screen.c` flash that cell and name it, or say there is no next layout, each for `feedback.c`'s time,
and hands `keymap.c` the layout `layout_choice.c` answers, if any,
and `options_file.c` the name `layout_choice_in_use` answers, which writes it to the SD card,
then sets the `ViewState` again.
Then, after every event, `backlight.c` takes the light `display.c` gives the mode and Backlight.

The link takes a second queue:
`transport_bluetooth.c`'s status callback, on the Bt thread,
or `transport_usb.c`'s, in the USB interrupt, puts `true` or `false` on the link queue,
and `app.c` hands it to `keymap.c`,
whose answer `actions.c` sends as a press's would be.

The battery takes a queue of its own:
`battery.c`'s callback, on the power service's thread, puts each event it is told of on it,
and `battery.c`, on the event loop's thread, keeps the charge and the charging from them and from what the power service reads at the opening,
then hands both to `app.c`, which writes them into the `ViewState` `screen.c` shows and sets it whole.

The wait takes a timer in `app.c`, started and stopped as `keymap.c`'s `keymap_wait` answers after every event.
Its end goes to `keymap.c` too, whose answer `actions.c` turns into withdrawing the link,
and `backlight.c` goes dark, as `display.c` says of the new mode.

At the opening, `app.c` hands `layout_choice.c` the name `options_file.c` reads from the SD card,
the folder `layout_folder_card.c` reads, the built-in layout and the notice it writes,
then `option_choice.c` the list `option_list_builtin.c` gives for the file `layout_choice_in_use` names,
then `options_file.c` each option `option_choice.c` opens with,
and `option_choice.c` the one `options_file.c` answers: read from the SD card, or the one handed where it reads none,
then `keymap.c` the layout `layout_choice.c` answers, whether that notice names a file, as `layout_notice.c` says, and the choice,
and writes the notice into the first `ViewState`, which every later one keeps.

The queues exist because every function of an event loop must be called from the thread that made it
(documented: [`event_loop.h`](https://github.com/flipperdevices/flipperzero-firmware/blob/1.5.1/furi/core/event_loop.h#L15)).
`screen.c` keeps the `ViewState` behind a mutex, set whole on the event loop's thread and drawn by the draw callback with the mutex held, on the GUI thread.
