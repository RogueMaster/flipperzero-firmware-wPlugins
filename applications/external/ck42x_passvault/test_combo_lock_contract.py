#!/usr/bin/env python3
"""Source-level regression checks: D-pad combo lock.

New vaults open with a combo of taps and holds on the arrows and OK. The
moves feed the same device-bound KDF a typed PIN does, so the lock is only
as loud as it has to be: every click's pitch comes from how many moves are
in, never from which key, and tap versus hold is felt, never heard.
"""
import re
from pathlib import Path

app = Path("ck42x_passvault.c").read_text(encoding="utf-8")
view = Path("ck42x_lock_view.c").read_text(encoding="utf-8")
workflow = Path(".github/workflows/build.yml").read_text(encoding="utf-8")


def body(source, signature, end_marker="\n}\n"):
    start = source.index(signature + " {")
    return source[start : source.index(end_marker, start)]


def sequence(name):
    start = view.index(f"static const NotificationSequence {name} = {{")
    return view[start : view.index("};", start)]


# Feedback never says which key: one click table indexed by move count.
press = body(view, "static bool ck_lock_input(InputEvent* event, void* context)")
assert "ck_lock_play_click(lock, lock->combo.length);" in press
assert re.search(r"ck_lock_play_click\([^)]*(button|event->key)", view) is None
assert "ck_combo_tone_hz(i)" in body(view, "CkLockView* ck_lock_view_alloc(void)")
for name in ("ck_seq_tap", "ck_seq_hold"):
    assert "ck_note" not in sequence(name), f"{name} must be silent (haptic only)"
    assert "&message_vibro_on" in sequence(name)

# Back is always consumed so the dispatcher never navigates behind the lock.
assert "if(event->key == InputKeyBack) {" in press

# Every unlock, combo or typed, passes the persisted cool-off guard.
assert app.count("ck_load_encrypted_entries(app, ") == 1
assert "ck_try_unlock(app, moves)" in body(
    app, "static void ck_combo_unlock(CkApp* app, const char* moves)"
)
assert "ck_try_unlock(app, app->input)" in body(
    app, "static void ck_handle_unlock_pin(CkApp* app)"
)
assert "ck_combo_backoff_ms(app->failures)" in app
assert "CK_GUARD_FILE" in body(
    app, "static void ck_guard_record(CkApp* app, bool unlocked)"
)
run = body(app, "int32_t ck42x_passvault_app(void* p)")
assert run.index("ck_guard_load(app);") < run.index("ck_begin_auth(app);")

# A combo vault records its length; new vaults start on the combo lock.
begin = body(app, "static void ck_begin_auth(CkApp* app)")
assert "CkLockModeUnlock" in begin and "CkLockModeSet" in begin
assert 'ck_show_text_input(app, CkInputUnlockPin, "Enter Master PIN", NULL)' in begin
confirm = body(app, "static void ck_combo_confirm(CkApp* app, const char* moves)")
assert "strcmp(moves, app->pending_pin)" in confirm
assert "ck_clear_pins(app);" in confirm

# Moves are wiped after use, and changing the combo keeps the old key on failure.
submit = body(app, "static void ck_handle_lock_submit(CkApp* app)")
assert "ck_secure_zero(moves, sizeof(moves));" in submit
rekey = body(
    app, "static bool ck_rekey(CkApp* app, const char* secret, uint8_t combo_len)"
)
assert "app->keyblock = previous;" in rekey

# Locking wipes the key material without leaving the app.
lock_now = body(app, "static void ck_lock_now(CkApp* app)")
for wipe in (
    "ck_secure_zero(app->vault_key",
    "ck_secure_zero(&app->keyblock",
    "ck_vault_store_reset(&app->vault)",
    "ck_stop_fido2(app)",
):
    assert wipe in lock_now, wipe
assert "ck_lock_now(app);" in body(
    app, "static bool ck_navigation_callback(void* context)"
)

# Idle auto-lock: the input observer only stamps time; the lock runs on the app thread.
observer = body(
    app, "static void ck_input_observer(const void* message, void* context)"
)
assert "vault" not in observer and "ck_lock_now" not in observer
assert "CkEventAutoLock" in body(app, "static void ck_idle_check(void* context)")
free_body = body(app, "static void ck_app_free(CkApp* app)")
assert "furi_pubsub_unsubscribe(app->input_events, app->input_observer);" in free_body
assert free_body.index("furi_timer_free(app->idle_timer);") < free_body.index(
    "view_dispatcher_free("
)

# CI builds the pure combo logic on the host.
assert "test_combo.c ck42x_combo.c" in workflow
assert "python3 test_combo_lock_contract.py" in workflow
print("combo lock contract OK")
