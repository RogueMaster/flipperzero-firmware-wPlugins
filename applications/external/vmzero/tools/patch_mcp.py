"""Patch flipper-zero-mcp so injected presses actually reach the GUI.

`input send <key> short` publishes a lone InputTypeShort onto the input pubsub.
The firmware's gui_input() drops any Short/Long that is not preceded by a Press
for the same key (applications/services/gui/gui.c, "non-complementary input"),
because it assumes the input service already produced the Press. The CLI, being
a raw pubsub publisher, never does -- so every agent press was silently ignored.

Rewrite the gesture helpers to emit the full Press -> Short/Long -> Release
sequence that the input service would have produced.

Idempotent: safe to re-run after `uv sync`. Run via `just patch-mcp`.
"""

import pathlib
import sys

MARKER = "_send_gesture"  # defined only by this patch

GUI_PATCH = '''
_GESTURE_KEYS = ("up", "down", "left", "right", "ok", "back")


def _send_gesture(f: Flipper, key: str, kind: str):
    """Emit a complete input gesture.

    The firmware's gui_input() discards a bare Short/Long that is not preceded by
    a Press for the same key, so replay the Press -> Short/Long -> Release triple
    that the input service itself would have produced.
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
'''

OLD_PRESS = '''    with Flipper() as f:
        out = f.cli(f"input send {button.lower()} {kind.lower()}") or f"sent {button} {kind}"'''

NEW_PRESS = '''    if button.lower() not in _GESTURE_KEYS:
        return f"invalid key: {button}"
    if kind.lower() not in ("press", "release", "short", "long"):
        return f"invalid kind: {kind}"
    with Flipper() as f:
        _send_gesture(f, button.lower(), kind.lower())
        out = f"sent {button} {kind}"'''

OLD_NAV = """            f.cli(f"input send {key} {kind or 'short'}")"""

NEW_NAV = """            _send_gesture(f, key, kind or "short")"""

OLD_UNLOCK = """        for _ in range(3):
            f.cli("input send back short")
            time.sleep(0.05)"""

NEW_UNLOCK = """        for _ in range(3):
            _send_gesture(f, "back", "short")
            time.sleep(0.05)"""


def main() -> int:
    path = pathlib.Path(sys.argv[1]) if len(sys.argv) > 1 else None
    if path is None:
        import flipper_mcp.tools.gui as gui

        path = pathlib.Path(gui.__file__)
    src = path.read_text()

    if MARKER in src:
        print(f"already patched: {path}")
        return 0

    replacements = [
        ("press helper", OLD_PRESS, NEW_PRESS),
        ("navigate helper", OLD_NAV, NEW_NAV),
        ("unlock helper", OLD_UNLOCK, NEW_UNLOCK),
    ]
    for name, old, new in replacements:
        if old not in src:
            print(f"ERROR: could not find {name} in {path}", file=sys.stderr)
            print(
                "The upstream file changed; update tools/patch_mcp.py.", file=sys.stderr
            )
            return 1
        src = src.replace(old, new, 1)

    # Insert the shared gesture helper after the VALID_KEYS definition.
    anchor = 'VALID_KEYS = {"up", "down", "left", "right", "ok", "back"}\n'
    if anchor not in src:
        print(f"ERROR: could not find VALID_KEYS in {path}", file=sys.stderr)
        return 1
    src = src.replace(anchor, anchor + GUI_PATCH, 1)

    path.write_text(src)
    print(f"patched: {path}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
