---
description: How a text file on the SD card gives the buttons other keys and labels, and three files to start from.
---

# Button layouts

A [layout file](../domain.md#layout-file) gives Up, Down, Left, Right and OK
other [actions](../domain.md#action) on a [tap](../domain.md#tap) and a [hold](../domain.md#hold).
Back stays as it is: a tap opens the options, a hold exits the app.
With no layout file the app uses the [built-in layout](../domain.md#built-in-layout), `Built-in`,
as [Using the app](using-the-remote.md#buttons) gives it.
The [layout skill](layout-skill.md) composes a file by questions.

## Where the files go

Layout files lie in `apps_data/f0_claude_remote/layout/` on the SD card,
under any names in ASCII.
A folder inside it, and a name that opens with a dot, as macOS's `._` files do, are passed over.

The app opens with the file `next layout` or the options moved to last, if it loads,
and with the first file by name that loads otherwise.
Names are ordered by their bytes:
`10-` before `20-`, and before `9-` too, a digit before a letter, a capital before a small letter.
The files are read at launch and at each press of `next layout` or of the options' `Layout` row.
So a file you add while the app runs can be moved to at once.
An edit to the layout in use shows after you move to another layout and back, or exit the app and open it again.
Make the folder yourself: the app only reads it.

## The file

A file opens with its type, its version and its name, and then holds a [block](../domain.md#block) for each tap or hold it assigns.
This is `30-read.txt`'s opening and first block:

```text
--8<-- "docs/layouts/30-read.txt:1:9"
```

- A line is a [field](../domain.md#field), written as its name, a colon and a space, then its value to the line's end, LF or CRLF.
- The space after the colon is needed: without it the value loses its first letter, and `text:clear` shows as `lear`.
- Any other space is part of the value: `action: up` with a space at its end is not taken, and `text` shows the space.
- To give no `mark` or `text`, leave its line out: in a file with LF, `text:` with nothing after the colon takes the next line as its value, and the file does not load.
- An empty line, a line that opens with `#` and a line with no colon are passed over.
- The opening is `Filetype: Claude Remote Layout`, `Version: 1` and `Name:`, in this order.
- `Name` is printable ASCII; the [status row](../domain.md#status-row) shows it, cut with `...` past 60 px.
- A block is `button`, `gesture`, `action`, `mark` and `text`, in this order; `mark` and `text` may be left out.
- Give each button and gesture one block: with a second, the file does not load.
- Keep the file within 4096 bytes: a larger one does not load.

`button` reads `Up`, `Down`, `Left`, `Right` or `OK`, and `gesture` `tap` or `hold`.
Field names and the opening's values are read as written;
`button`, `gesture`, `action` and `mark` take either case.
The specs [`layout-composing`](https://github.com/petr-korobeinikov/f0-claude-remote/blob/develop/openspec/specs/layout-composing/spec.md)
and [`action-assigning`](https://github.com/petr-korobeinikov/f0-claude-remote/blob/develop/openspec/specs/action-assigning/spec.md) hold the whole form.

A tap or a hold no block names does nothing,
and its [half](../domain.md#half) of the [ring](../domain.md#ring) shows the look the options' `Unassigned` picks, dots until changed.

## Actions

| `action` | Gives | On |
|---|---|---|
| Keys, as [Keys](#keys) names them | Sends them, in order | A tap or a hold |
| `voice` | Dictates until this same button is released, as OK's hold does in the built-in layout | A hold only |
| `next layout` | Opens the next layout file | A tap or a hold |

`next layout` opens the next file by name that loads, past the one in use, then round from the first.
A file that does not load is passed over with no notice.
With none to open, the layout in use stays and the status row reads `No next layout` for 3 s.
It sends no key, and neither buzzes nor flashes.

## From the options

While a file gives the layout, the options open with `Layout`, its value the layout's name, cut with `...` past the status row's 60 px, in smaller letters.
A tap on Right there opens the next layout, as `next layout` does,
and a tap on Left the one before by name, round from the last.
The row reads the new name at once, and the main screen takes the layout.
With none to open, the row stays as it was,
and the status row reads `No next layout` if Back returns to the main screen within 3 s.

`Unassigned` follows it and picks how a half no block names looks:
`Dots`, `Tread` or `Cross`, `Dots` until changed.
Left and Right step through them, the row showing the look itself,
and the main screen takes it at once.
Three rows show at a time, and Down past the third scrolls to `Backlight`.
With the built-in layout the options show neither `Layout` nor `Unassigned`.

A file's `/clear` earns no XP, whatever keys run it:
the dolphin's 10 XP are the built-in layout's Left hold's alone.

## Keys

An action's keys are names Claude Code's [`keybindings.json`](https://code.claude.com/docs/en/keybindings) takes,
one space between them, in either case, as many as the file has room for:

- `up`, `down`, `left`, `right`, `enter`, `esc`, `tab`, `space`, `backspace`, `delete`, `home`, `end`, `pageup` and `pagedown`;
- `ctrl+` and a letter, as `ctrl+x ctrl+p ctrl+p`.

Only these short names are taken: `esc`, not `escape`; `enter`, not `return`.
Eight letters are refused, as Claude Code or the terminal takes them first:

| Letter | Taken by |
|---|---|
| `ctrl+c` | Claude Code: interrupt |
| `ctrl+d` | Claude Code: exit |
| `ctrl+h` | Claude Code: the backspace byte |
| `ctrl+i` | Claude Code: received as Tab |
| `ctrl+m` | Claude Code: received as Enter |
| `ctrl+a` | GNU screen's prefix |
| `ctrl+b` | tmux's prefix |
| `ctrl+z` | The terminal: suspends the process |

Claude Code lists the first five as [reserved shortcuts](https://code.claude.com/docs/en/keybindings#reserved-shortcuts),
the last three as [terminal conflicts](https://code.claude.com/docs/en/keybindings#terminal-conflicts).

## Labels

`mark` names a [mark](../domain.md#mark), one of nine:

| `mark` | Picture |
|---|---|
| `Up`, `Down`, `Left`, `Right` | That arrow |
| `PageUp`, `PageDown` | An arrow to a bar |
| `Enter` | Enter's arrow |
| `Command` | A slash |
| `Voice` | A microphone |

`text` is printable ASCII, kept as written.
OK shows the mark alone, and the text only after `Sent:` in the status row.
A tap or a hold shows the mark, then the text, and the two share their half, each as wide as it needs.
When both do not fit, the narrower stays whole and the wider is cut with `...`, or each is cut in half the plate.
A half no block names leaves the other as much room as it needs.

## Mistakes

A mistake costs either the whole file or one block:

| Mistake | Notice | Costs |
|---|---|---|
| Over 4096 bytes | `file is too large` | The file |
| `Filetype` missing, out of place or another type | `not a layout file` | The file |
| `Version` missing, out of place or not `1` | `Version missing or unknown` | The file |
| `Name` missing, out of place, empty or not printable ASCII | `Name missing or not ASCII` | The file |
| A field out of order, or of another name | `unexpected field` | The file |
| A button and gesture named twice | `button and gesture repeat` | The file |
| `button` none of the five, `Back` included | `unknown button` | The block |
| `gesture` missing, or neither `tap` nor `hold` | `gesture missing or unknown` | The block |
| No `action` | `action missing` | The block |
| `voice` on a tap | `voice needs a hold` | The block |
| A key named another way, or a reserved letter | `unknown or reserved key` | The block |
| `mark` none of the nine | `unknown mark` | The block |
| `text` empty, or not printable ASCII | `text empty or not ASCII` | The block |

At launch a [notice](../domain.md#notice) tells of one mistake, in the first file by name that has any,
whichever layout the app opens with:
`Layout not loaded` for a file, `Block not loaded` for a block,
then the file's name, the line if the mistake has one, and the mistake's words.
Once it is fixed, the next launch tells of the next one, if any.
A tap of OK goes on, and [Using the app](using-the-remote.md#screens) tells what else the screen does.
The app opens with a layout that loads, or with `Built-in` where none does,
and the tap or hold of a block not loaded looks as one no block names.

## `keybindings.json`

A line `command:<name>` in `keybindings.json` runs `/<name>`.
A file's lines join the `Chat` binding block from [Claude Code setup](claude-code-setup.md),
on chords Claude Code does not bind itself:
it takes Ctrl+X with Ctrl+A, Ctrl+B, Ctrl+E, Ctrl+K, Ctrl+R and Ctrl+S
([unbind default shortcuts](https://code.claude.com/docs/en/keybindings#unbind-default-shortcuts)).
A chord names its area, then the verb: Ctrl+X, Ctrl+P for OpenSpec, then the command's letter.
Ctrl+O is left out, as a terminal multiplexer may take it as its prefix.

Tried on Claude Code 2.1.332.

## Examples

The three files go into the folder as they are, and Right's hold moves between them.

### Default

[`10-default.txt`](../layouts/10-default.txt){ download }:
The built-in layout, but Right's hold opens the next layout, not Esc.

```text
--8<-- "docs/layouts/10-default.txt"
```

It takes the binding block from [Claude Code setup](claude-code-setup.md) alone.

### OpenSpec

[`20-openspec.txt`](../layouts/20-openspec.txt){ download }:
`Default` with OpenSpec's two commands on Up's and Down's holds.

```text
--8<-- "docs/layouts/20-openspec.txt"
```

Its lines, beside those of [Claude Code setup](claude-code-setup.md);
apply takes `g`, as `ctrl+a` is reserved:

```json
{
  "context": "Chat",
  "bindings": {
    "ctrl+x ctrl+p ctrl+p":
      "command:openspec-propose",
    "ctrl+x ctrl+p ctrl+g":
      "command:openspec-apply-change"
  }
}
```

### Read

[`30-read.txt`](../layouts/30-read.txt){ download }:
Up and Down page through the conversation, Left's hold stops a turn, and four halves stay unassigned.

```text
--8<-- "docs/layouts/30-read.txt"
```

It takes the binding block from [Claude Code setup](claude-code-setup.md) alone.
PageUp and PageDown scroll only under [fullscreen rendering](https://code.claude.com/docs/en/fullscreen),
which `/tui fullscreen` turns on.
