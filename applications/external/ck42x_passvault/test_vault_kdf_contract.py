#!/usr/bin/env python3
"""Source-level regression checks: v2 vault key handling.

A v2 vault wraps a data key under PBKDF2(PIN) mixed with a secret from the
Flipper's secure enclave, so a copied SD card cannot be brute-forced offline.
v1 vaults still open with the legacy KDF and are upgraded in place, keeping
their data key so the FIDO2 store (encrypted under it) keeps working.
"""
from pathlib import Path

app = Path("ck42x_passvault.c").read_text(encoding="utf-8")
workflow = Path(".github/workflows/build.yml").read_text(encoding="utf-8")


def body(signature, end_marker="\n}\n"):
    start = app.index(signature + " {")
    return app[start : app.index(end_marker, start)]


# One SHA-256, one legacy KDF: the copies inside the app are gone.
assert '#include "ck42x_vault_crypto.h"' in app
for gone in (
    "CkSha256Ctx",
    "CK42X-PassVault-KDF-v1",
    "ck_derive_key_from_pin",
    '"PIN: 4+ chars"',
):
    assert gone not in app, f"leftover: {gone}"
assert "#define CK_PIN_MIN_LEN" not in app

# Device secret comes from the enclave's per-device key and is always unloaded.
device = body(
    "static bool ck_device_secret(const uint8_t salt[CK_VC_SALT_LEN], uint8_t out[32])"
)
assert (
    "furi_hal_crypto_enclave_ensure_key(FURI_HAL_CRYPTO_ENCLAVE_UNIQUE_KEY_SLOT)"
    in device
)
load_at = device.index(
    "furi_hal_crypto_enclave_load_key(FURI_HAL_CRYPTO_ENCLAVE_UNIQUE_KEY_SLOT"
)
encrypt_at = device.index("furi_hal_crypto_encrypt(")
unload_at = device.index(
    "furi_hal_crypto_enclave_unload_key(FURI_HAL_CRYPTO_ENCLAVE_UNIQUE_KEY_SLOT)"
)
assert load_at < encrypt_at < unload_at
assert "ck_vc_device_challenge(" in device

# Sealing wraps the current data key; it never re-derives it from the PIN.
seal = body(
    "static bool ck_seal_vault_key(CkApp* app, const char* pin, uint8_t combo_len)"
)
assert "CK_VC_FLAG_DEVICE_BOUND" in seal
assert (
    "block.flags |= CK_VC_FLAG_COMBO;" in seal
    and "block.combo_len = combo_len;" in seal
)
assert "CK_KDF_ITERATIONS" in seal
assert "ck_keyblock_kek(pin, &block, kek)" in seal
kek = body(
    "static bool ck_keyblock_kek(\n    const char* pin,\n    const CkVaultKeyBlock* block,\n    uint8_t kek[CK_VC_KEY_LEN])"
)
assert "ck_device_secret(block->salt, device)" in kek
assert "ck_vc_kek(pin, block, bound ? device : NULL, kek)" in kek
assert "furi_hal_crypto_gcm_encrypt_and_tag(" in seal
assert "app->vault_key" in seal
assert "furi_hal_random_fill_buf(app->vault_key" not in seal

# Loading understands both formats; v1 goes through the legacy KDF.
load = body("static bool ck_load_encrypted_entries(CkApp* app, const char* pin)")
assert "ck_vc_detect(" in load
assert "CkVaultFormatV2" in load and "CkVaultFormatV1" in load
assert "ck_vc_legacy_kdf(" in load
assert "ck_vc_parse_keyblock(" in load
assert "furi_hal_crypto_gcm_decrypt_and_verify(" in load
assert "app->vault_format" in load

# Saving always writes v2, atomically (temp file, then rename over the vault).
save = body("static bool ck_save_entries(CkApp* app)")
assert "ck_vc_write_keyblock(" in save
assert "CK_VAULT_TEMP_FILE" in save
assert "storage_common_rename(" in save
assert "ck_vault_magic" not in save

# PIN policy: 6+ for any new PIN, legacy 4+ still accepted to unlock old vaults.
show_input = body(
    "static void ck_show_text_input(CkApp* app, CkInputStage stage, const char* header, char* initial)"
)
assert "CK_VC_LEGACY_PIN_MIN_LEN" in show_input
assert "CK_VC_PIN_MIN_LEN" in show_input
assert "CkInputNewPin" in app and "CkInputConfirmPin" in app
new_pin = body("static void ck_handle_new_pin(CkApp* app)")
assert "ck_vc_pin_ok_for_new(app->input)" in new_pin
confirm = body("static void ck_handle_confirm_pin(CkApp* app)")
assert "PINs differ" in confirm
assert "ck_create_vault(" in confirm and "ck_upgrade_vault(" in confirm
upgrade = body("static bool ck_upgrade_vault(CkApp* app, const char* pin)")
assert "ck_seal_vault_key(app, pin, 0) && ck_save_entries(app)" in upgrade

# New vaults get a random data key.
create = body(
    "static bool ck_create_vault(CkApp* app, const char* pin, uint8_t combo_len)"
)
assert "furi_hal_random_fill_buf(app->vault_key, CK_VC_KEY_LEN)" in create
assert create.index("furi_hal_random_fill_buf(app->vault_key") < create.index(
    "ck_seal_vault_key(app, pin, combo_len)"
)

# A locked app never reaches the menu: Back from a failure screen or a forced upgrade exits.
handler = body("static void ck_handle_event(CkApp* app, uint32_t event)")
locked = handler[: handler.index("if(event == CkEventAdd)")]
assert "if(event == CkEventWidgetBack) view_dispatcher_stop(app->dispatcher);" in locked
nav = body("static bool ck_navigation_callback(void* context)")
assert "if(!app->unlocked || app->upgrading) {" in nav

# Unlocking a v1 vault upgrades it: silently for 6+ PINs, via a new PIN otherwise.
unlock = body("static void ck_handle_unlock_pin(CkApp* app)")
assert "CkVaultFormatV1" in unlock
assert "ck_vc_pin_ok_for_new(app->input)" in unlock
assert "ck_upgrade_vault(" in unlock
assert "app->upgrading = true;" in unlock
assert "CkInputNewPin" in unlock

# CI runs the host tests.
assert "test_vault_crypto.c ck42x_vault_crypto.c ck42x_sha256.c" in workflow
assert "python3 test_vault_kdf_contract.py" in workflow

print("vault kdf contract OK")
