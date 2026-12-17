# `flipper_press` / `flipper_navigate` never reach the GUI

## Summary

Every button press sent by `flipper_press`, `flipper_navigate` and
`flipper_unlock` is silently discarded by the firmware. The tools report
success, so the failure looks like "the app ignored my input" rather than
"the input never arrived".

`input send <key> short` publishes a lone `InputTypeShort` event onto the
input pubsub. The firmware's GUI rejects that event before any application
sees it, because a `Short` is only accepted when it is preceded by a `Press`
for the same key.

The net effect is that **agent-driven UI testing does not work at all** on
stock firmware: navigation, menu selection and keypad unlock are all no-ops.

## Steps to reproduce

Use any application that reacts to a keypress, e.g. built-in `Momentum`/menu,
or open any app with a list.

1. Note the screen.
2. Move the selection:

   ```python
   flipper_press("down")
   ```

3. Take a screenshot.

The selection does not move. No error is returned — `flipper_press` reports
`sent down short`.

Repeat with Back in a menu: the app does not exit.

## Cause

`flipper_mcp/tools/gui.py` emits a single event per press:

```python
out = f.cli(f"input send {button.lower()} {kind.lower()}")
```

so a press becomes exactly one CLI call: `input send down short`.

That call goes to `input_cli_send()` in
`applications/services/input/input_cli.c`. Unlike the input service's own
path, it publishes **straight onto the input pubsub** and never emits the
`Press`/`Release` pair that frames a real button gesture:

```c
if(parsed) {
    furi_pubsub_publish(event_pubsub, &event);
}
```

The GUI subscribes to that same pubsub and applies a complementarity check
before dispatching to the focused view port
(`applications/services/gui/gui.c`, `gui_input()`):

```c
    // Check input complementarity
    uint8_t key_bit = (1 << input_event->key);
    if(input_event->type == InputTypeRelease) {
        gui->ongoing_input &= ~key_bit;
    } else if(input_event->type == InputTypePress) {
        gui->ongoing_input |= key_bit;
    } else if(!(gui->ongoing_input & key_bit)) {
        FURI_LOG_D(TAG, "non-complementary input, discarding key: %s type: %s ...");
        return;   // <-- every injected Short dies here
    }
```

`ongoing_input` is only ever set by an `InputTypePress`, which the CLI never
sends. So the `Short` always falls into the final branch and is dropped.

Two things make this hard to notice:

- The CLI returns exit status 0 and prints nothing, so the tool cannot tell
  the event was dropped.
- The device's `input dump` command subscribes to the *same* pubsub, so it
  also prints nothing — the event is published, it is just rejected later.

## Why the tools cannot simply rely on `input send`

`input send` is a raw pubsub injector, not a gesture synthesiser. Anything
consuming input through `gui` (that is: every on-device application and menu)
will apply the complementarity check and reject a lone `Short`/`Long`. Sending
the full gesture is therefore required, not optional.

## Fix

Emit the complete gesture the input service would have produced:
`Press` → `Short` (or `Long`) → `Release`.

```python
def _send_gesture(f, key: str, kind: str):
    """Emit a complete input gesture.

    The firmware discards a bare Short/Long that is not preceded by a Press for
    the same key, so replay the Press -> Short/Long -> Release triple that the
    input service itself produces.
    """
    if kind == "press":
        f.cli(f"input send {key} press")
        return
    if kind == "release":
        f.cli(f"input send {key} release")
        return
    f.cli(f"input send {key} press")
    f.cli(f"input send {key} {kind}")
    f.cli(f"input send {key} release")
```

and route `flipper_press`, `flipper_navigate` and `flipper_unlock` through it.

Notes for the implementation:

- `Long` needs no hold delay: verified on 1.5.1 that `Press` → `Long` →
  `Release` with no intervening sleep reaches the app. `gui_input()` checks only
  complementarity, not elapsed time, because the input service is normally
  responsible for deciding Short vs Long. If a host-side hold matters for a
  specific app, insert the delay in `_send_gesture` rather than at call sites.
- The loop in `flipper_navigate` must not share one `Press` across several
  keys; each key needs its own triple, otherwise the second key's `Short` is
  rejected while the first key is still "down".
- `flipper_press(kind="short")` sending three CLI commands instead of one is
  fine — a short gesture is ~3 round-trips, and correctness matters far more
  than the few milliseconds here.

## Environment

- `flipper-zero-mcp` 0.2.1 (`8b22071`)
- Flipper Zero, stock firmware 1.5.1 (API 88.2, target f7)
- Linux, USB serial (`/dev/ttyACM0`)

## Verification

With the fix applied, from a list app:

1. `flipper_press("down", screenshot=True)` — the selection moves one row.
2. `flipper_navigate("down,down,ok")` — the third item opens.
3. `flipper_unlock()` — the lock screen clears.

Before the fix all three are no-ops, and the screenshot is byte-identical to
the one taken before the call.
