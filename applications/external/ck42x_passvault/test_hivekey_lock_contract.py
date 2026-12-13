#!/usr/bin/env python3
"""Source-level regression checks: HiveKey "Lock this computer".

The lock shortcut rides the same HID session as password typing, so it must
get the same host-readiness wait, settle, release hold, and USB restore.
"""
from pathlib import Path

source = Path("ck42x_passvault.c").read_text(encoding="utf-8")


def body(signature, end_marker="\n}\n"):
    start = source.index(signature + " {")
    return source[start : source.index(end_marker, start)]


main_menu = body("static void ck_show_main(CkApp* app)")
assert '"HiveKey: Lock Computer"' in main_menu
assert "CkEventHiveKey" in main_menu

menu = body("static void ck_show_hivekey_menu(CkApp* app)")
assert "app->menu_mode = CkMenuModeHiveKey;" in menu
for label, event in (
    ('"Lock Omarchy / Linux"', "CkEventLockOmarchy"),
    ('"Lock Windows"', "CkEventLockWindows"),
    ('"Lock macOS"', "CkEventLockMac"),
):
    assert label in menu, label
    assert event in menu, event

assert (
    "#define CK_LOCK_OMARCHY (KEY_MOD_LEFT_GUI | KEY_MOD_LEFT_CTRL | HID_KEYBOARD_L)"
    in source
)
assert "#define CK_LOCK_WINDOWS (KEY_MOD_LEFT_GUI | HID_KEYBOARD_L)" in source
assert (
    "#define CK_LOCK_MAC (KEY_MOD_LEFT_CTRL | KEY_MOD_LEFT_GUI | HID_KEYBOARD_Q)"
    in source
)

session = body(
    "static CkInjectResult ck_hid_session(CkApp* app, const char* text, uint16_t combo)"
)
wait_at = session.index("ck_hid_wait_connected(CK_HID_CONNECT_TIMEOUT_MS)")
settle_at = session.index("CK_HID_HOST_SETTLE_MS")
combo_at = session.index("furi_hal_hid_kb_press(combo)")
type_at = session.index("ck_hid_type_string(text)")
assert wait_at < settle_at < combo_at, "combo must wait for the host"
assert settle_at < type_at, "typing must wait for the host"
assert "CK_HID_RELEASE_HOLD_MS" in session[max(combo_at, type_at) :]
assert "ck_restore_usb(app);" in session[max(combo_at, type_at) :]

inject = body("static CkInjectResult ck_inject_selected(CkApp* app)")
assert "ck_hid_session(app, app->vault.entries[app->selected].password, 0)" in inject

lock = body("static void ck_lock_computer(CkApp* app, uint16_t combo)")
assert "ck_hid_session(app, NULL, combo)" in lock
assert '"Lock Sent"' in lock
assert '"Host Not Ready"' in lock

handler = body("static void ck_handle_event(CkApp* app, uint32_t event)")
assert "ck_show_hivekey_menu(app);" in handler
assert "ck_lock_computer(app, CK_LOCK_OMARCHY);" in handler
assert "ck_lock_computer(app, CK_LOCK_WINDOWS);" in handler
assert "ck_lock_computer(app, CK_LOCK_MAC);" in handler
print("OK: HiveKey lock contract checks passed")
