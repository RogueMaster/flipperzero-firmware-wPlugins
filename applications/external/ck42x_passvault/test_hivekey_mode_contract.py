#!/usr/bin/env python3
"""Source-level regression checks: HiveKey plug-in unlock mode.

HiveKey is the FIDO2 service with one extra permission: silent (up:false)
assertions for the pam://hivekey RP only. Plain FIDO2 mode must never get it,
and the old lock-shortcut menu stays gone (a keyboard hotkey is faster).
"""
from pathlib import Path

app = Path("ck42x_passvault.c").read_text(encoding="utf-8")
service = Path("ck42x_fido2_service.c").read_text(encoding="utf-8")
header = Path("ck42x_fido2_service.h").read_text(encoding="utf-8")


def body(source, signature, end_marker="\n}\n"):
    start = source.index(signature + " {")
    return source[start : source.index(end_marker, start)]


# Main menu: one HiveKey entry, no lock shortcuts.
main_menu = body(app, "static void ck_show_main(CkApp* app)")
assert '"HiveKey"' in main_menu
assert "CkEventHiveKey" in main_menu
for gone in (
    "Lock Computer",
    "CK_LOCK_",
    "ck_show_hivekey_menu",
    "ck_lock_computer",
    "CkEventLock",
):
    assert gone not in app, f"lock-menu leftover: {gone}"

# Mode switch happens before the USB security key starts, both directions.
assert (
    "void ck_fido2_service_set_hivekey(CkFido2Service* service, bool hivekey);"
    in header
)
hivekey = body(app, "static void ck_show_hivekey(CkApp* app)")
assert hivekey.index("app->hivekey_mode = true;") < hivekey.index(
    "ck_show_security_key(app);"
)
security = body(app, "static void ck_show_security_key(CkApp* app)")
set_at = security.index(
    "ck_fido2_service_set_hivekey(app->fido2_service, app->hivekey_mode);"
)
assert set_at < security.index("ck_fido2_service_start(app->fido2_service)")
assert '"Plug in: unlock\\nUnplug: lock' in security
handler = body(app, "static void ck_handle_event(CkApp* app, uint32_t event)")
assert "ck_show_hivekey(app);" in handler
fido_event = handler[handler.index("event == CkEventSecurityKey") :]
assert "app->hivekey_mode = false;" in fido_event[: fido_event.index("}")]

# Service: silent path only in HiveKey mode, only for the pam://hivekey RP.
assert '#define CK_FIDO2_HIVEKEY_RP "pam://hivekey"' in service
silent = body(
    service,
    "static bool ck_fido2_silent_allowed(void* context, const uint8_t rp_id_hash[32])",
)
assert "service->hivekey" in silent
assert "CK_FIDO2_HIVEKEY_RP" in silent
worker = body(service, "static int32_t ck_fido2_worker(void* context)")
assert ".silent_allowed = service->hivekey ? ck_fido2_silent_allowed : NULL," in worker
setter = body(
    service, "void ck_fido2_service_set_hivekey(CkFido2Service* service, bool hivekey)"
)
assert "service->running" in setter, "mode must not flip under a live worker"
print("OK: HiveKey mode contract checks passed")
