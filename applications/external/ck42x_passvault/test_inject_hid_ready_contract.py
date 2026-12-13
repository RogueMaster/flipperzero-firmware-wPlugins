#!/usr/bin/env python3
"""Source-level regression checks: password injection must wait for the host.

Typing before the host finishes enumerating the HID keyboard drops every
keystroke silently. Hubs and some Linux hosts take ~1 s to enumerate, so a
fixed sleep is not enough.
"""
from pathlib import Path

source = Path("ck42x_passvault.c").read_text(encoding="utf-8")

assert "static bool ck_hid_wait_connected(uint32_t timeout_ms)" in source

inject_start = source.index("static CkInjectResult ck_hid_session")
inject_end = source.index("static CkInjectResult ck_inject_selected", inject_start)
inject = source[inject_start:inject_end]

wait_at = inject.index("ck_hid_wait_connected(CK_HID_CONNECT_TIMEOUT_MS)")
type_at = inject.index("ck_hid_type_string(")
assert wait_at < type_at, "must wait for the host before typing"
assert (
    inject.index("CK_HID_HOST_SETTLE_MS") < type_at
), "must let the host input stack settle"
assert (
    "CK_HID_RELEASE_HOLD_MS" in inject[type_at:]
), "must hold HID briefly after the last key"
assert "CkInjectNoHost" in inject
assert "CkInjectDropped" in inject
assert "ck_hid_session(app, app->vault.entries[app->selected].password, 0)" in source

type_start = source.index("static bool ck_hid_type_string")
type_end = source.index("static", type_start + 10)
typer = source[type_start:type_end]
assert (
    "if(!furi_hal_hid_kb_press(key))" in typer
), "a dropped key press must be reported"

assert '"Host Not Ready"' in source
