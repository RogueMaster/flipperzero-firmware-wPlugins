#include <furi.h>
#include <furi_hal.h>
#include <gui/gui.h>
#include <gui/view_dispatcher.h>
#include <gui/modules/submenu.h>
#include <gui/modules/text_input.h>
#include <gui/modules/widget.h>
#include <gui/modules/dialog_ex.h>
#include <storage/storage.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <ck42x_passvault_icons.h>

#include "ck42x_fido2_service.h"
#include "ck42x_vault_store.h"
#include "ck42x_vault_crypto.h"

#define CK_TAG            "CK42XPassVault"
#define CK_INPUT_LEN      72
/* Sanity bound for a corrupt vault file, not an entry-count cap. */
#define CK_MAX_VAULT_FILE (256U * 1024U)

#define CK_PLAINTEXT_FILE APP_DATA_PATH("vault.tsv")
#define CK_VAULT_FILE     APP_DATA_PATH("vault.pv1")
#define CK_VAULT_TEMP_FILE APP_DATA_PATH("vault.pv1.tmp")

/* PBKDF2-HMAC-SHA256 rounds for new and re-sealed vaults; stored per vault. */
#define CK_KDF_ITERATIONS 10000U

#define CK_HID_POLL_MS             50U
#define CK_HID_CONNECT_TIMEOUT_MS  4000U
#define CK_HID_HOST_SETTLE_MS      2500U

#define CK_HID_RELEASE_HOLD_MS     400U

typedef enum {
    CkViewMain = 0,
    CkViewTextInput,
    CkViewWidget,
    CkViewDialog,
} CkView;

typedef enum {
    CkMenuModeMain = 0,
    CkMenuModeGenerateOrCustom,
    CkMenuModePreset,
} CkMenuMode;

typedef enum {
    CkInputAccount = 0,
    CkInputUsername,
    CkInputCustomPassword,
    CkInputNewPin,
    CkInputConfirmPin,
    CkInputUnlockPin,
} CkInputStage;

typedef enum {
    CkDialogSave = 0,
    CkDialogInjectConfirm,
    CkDialogFido2Presence,
} CkDialogPurpose;

typedef enum {
    CkInjectOk = 0,
    CkInjectNoSwitch,
    CkInjectNoHost,
    CkInjectDropped,
} CkInjectResult;

typedef enum {
    CkEventAdd = 1,
    CkEventAbout = 2,
    CkEventSecurityKey = 3,
    CkEventMacKeyboardSetup = 4,
    CkEventHiveKey = 5,
    CkEventSavedBase = 0x1000,
    CkEventTextDone = 300,
    CkEventChooseGenerate = 400,
    CkEventChooseCustom = 401,
    CkEventChooseKeepExisting = 402,
    CkEventPresetMemorable = 500,
    CkEventPresetStrict = 501,
    CkEventPresetLong = 502,
    CkEventPresetNoSymbol = 503,
    CkEventWidgetBack = 600,
    CkEventWidgetInject = 601,
    CkEventWidgetEdit = 602,
    CkEventDialogRight = 700,
    CkEventDialogLeft = 701,
} CkEvent;

typedef enum {
    CkPresetMemorable = 0,
    CkPresetStrict,
    CkPresetLong,
    CkPresetNoSymbol,
} CkPreset;

typedef struct {
    Gui* gui;
    ViewDispatcher* dispatcher;
    Submenu* submenu;
    TextInput* text_input;
    Widget* widget;
    DialogEx* dialog;
    Storage* storage;

    CkVaultStore vault;
    int32_t selected;

    CkVaultEntry draft;
    char input[CK_INPUT_LEN];
    CkView current_view;
    CkMenuMode menu_mode;
    CkInputStage input_stage;
    CkDialogPurpose dialog_purpose;
    FuriHalUsbInterface* previous_usb;
    FuriHalUsbInterface* mac_previous_usb;
    CkFido2Service* fido2_service;
    bool security_key_view;
    bool hivekey_mode;
    bool mac_setup_view;
    bool mac_setup_keys_sent;
    bool mac_hid_active;
    bool editing_entry;

    uint8_t vault_key[CK_VC_KEY_LEN];
    CkVaultKeyBlock keyblock;
    CkVaultFormat vault_format;
    char pending_pin[CK_INPUT_LEN];
    bool upgrading;
    bool unlocked;
} CkApp;

static void ck_show_main(CkApp* app);
static void ck_show_text_input(CkApp* app, CkInputStage stage, const char* header, char* initial);
static void ck_show_save_dialog(CkApp* app);
static void ck_show_entry_widget(CkApp* app);
static void ck_begin_edit(CkApp* app);
static void ck_show_about(CkApp* app);
static void ck_show_security_key(CkApp* app);
static void ck_show_hivekey(CkApp* app);
static void ck_show_mac_keyboard_setup(CkApp* app);
static void ck_send_mac_ansi_keys(CkApp* app);
static void ck_finish_mac_keyboard_setup(CkApp* app);
static void ck_stop_mac_keyboard_setup(CkApp* app);
static void ck_show_fido2_presence(CkApp* app);
static void ck_stop_fido2(CkApp* app);
static void ck_show_inject_confirm(CkApp* app);
static void ck_handle_event(CkApp* app, uint32_t event);
static void ck_begin_auth(CkApp* app);

static void ck_copy(char* dst, size_t dst_size, const char* src) {
    if(dst_size == 0) return;
    snprintf(dst, dst_size, "%s", src ? src : "");
}

static void ck_sanitize(char* text) {
    for(char* p = text; *p; p++) {
        if(*p == '\t' || *p == '\r' || *p == '\n') *p = ' ';
    }
}

static uint32_t ck_random_index(uint32_t max) {
    if(max == 0) return 0;
    return furi_hal_random_get() % max;
}

static void ck_secure_zero(void* ptr, size_t len) {
    volatile uint8_t* p = ptr;
    while(len--)
        *p++ = 0;
}

static bool ck_password_exists(const CkApp* app, const char* password) {
    if(!password || password[0] == '\0') return true;
    for(size_t i = 0; i < app->vault.count; i++) {
        if(strcmp(app->vault.entries[i].password, password) == 0) return true;
    }
    return false;
}

static void ck_make_password_unique(CkApp* app, char* password, size_t password_size) {
    if(!ck_password_exists(app, password)) return;

    char base[CK_PASSWORD_LEN];
    ck_copy(base, sizeof(base), password);

    for(uint32_t suffix = 0; suffix < 1000; suffix++) {
        snprintf(password, password_size, "%.*s%03lu", 60, base, (unsigned long)suffix);
        if(!ck_password_exists(app, password)) return;
    }
}

static const char* const ck_adjs[] = {
    "Amber",
    "Atomic",
    "Black",
    "Bright",
    "Cyber",
    "Drift",
    "Echo",
    "Iron",
    "Lunar",
    "Neon",
    "Nova",
    "Obsidian",
    "Rapid",
    "Solar",
    "Stone",
    "Velvet"};

static const char* const ck_nouns[] = {
    "Badger",
    "Falcon",
    "Harbor",
    "Mantis",
    "Otter",
    "Pioneer",
    "Raven",
    "River",
    "Rocket",
    "Signal",
    "Tiger",
    "Vector",
    "Wolf",
    "Anchor",
    "Forge",
    "Summit"};

static const char* const ck_symbols = "!@#$%&*?";
static const char* const ck_chars_upper = "ABCDEFGHJKLMNPQRSTUVWXYZ";
static const char* const ck_chars_lower = "abcdefghijkmnopqrstuvwxyz";
static const char* const ck_chars_digits = "23456789";

static char ck_pick_from(const char* alphabet) {
    return alphabet[ck_random_index(strlen(alphabet))];
}

static void ck_generate_password(CkPreset preset, char* out, size_t out_size) {
    const char* a1 = ck_adjs[ck_random_index(COUNT_OF(ck_adjs))];
    const char* a2 = ck_adjs[ck_random_index(COUNT_OF(ck_adjs))];
    const char* n1 = ck_nouns[ck_random_index(COUNT_OF(ck_nouns))];
    const char* n2 = ck_nouns[ck_random_index(COUNT_OF(ck_nouns))];
    uint32_t num = 10 + ck_random_index(90);
    char sym = ck_symbols[ck_random_index(strlen(ck_symbols))];

    if(preset == CkPresetMemorable) {
        snprintf(out, out_size, "%s%s%s%lu%c", a1, n1, n2, (unsigned long)num, sym);
    } else if(preset == CkPresetLong) {
        snprintf(
            out,
            out_size,
            "%s%s%s%lu%c",
            a1,
            n1,
            n2,
            (unsigned long)(100 + ck_random_index(900)),
            sym);
    } else if(preset == CkPresetNoSymbol) {
        snprintf(
            out, out_size, "%s%s%s%lu", a1, n1, a2, (unsigned long)(100 + ck_random_index(900)));
    } else {
        /* Strict mixed 16+ while still chunked enough to read aloud. */
        char tail[9];
        for(size_t i = 0; i < sizeof(tail) - 1; i++) {
            switch(i % 4) {
            case 0:
                tail[i] = ck_pick_from(ck_chars_upper);
                break;
            case 1:
                tail[i] = ck_pick_from(ck_chars_lower);
                break;
            case 2:
                tail[i] = ck_pick_from(ck_chars_digits);
                break;
            default:
                tail[i] = ck_pick_from(ck_symbols);
                break;
            }
        }
        tail[sizeof(tail) - 1] = '\0';
        snprintf(out, out_size, "%s%s%s", a1, n1, tail);
    }
}

static FuriString* ck_app_data_path(CkApp* app, const char* app_data_file) {
    FuriString* path = furi_string_alloc_set(app_data_file);
    storage_common_resolve_path_and_ensure_app_directory(app->storage, path);
    return path;
}

static bool ck_file_exists(CkApp* app, const char* app_data_file) {
    FuriString* path = ck_app_data_path(app, app_data_file);
    bool exists = storage_common_stat(app->storage, furi_string_get_cstr(path), NULL) == FSE_OK;
    furi_string_free(path);
    return exists;
}

static bool ck_remove_file(CkApp* app, const char* app_data_file) {
    FuriString* path = ck_app_data_path(app, app_data_file);
    bool ok = storage_simply_remove(app->storage, furi_string_get_cstr(path));
    furi_string_free(path);
    return ok;
}

static bool ck_parse_entries(CkApp* app, char* buf) {
    return ck_vault_store_parse(&app->vault, buf);
}

static bool ck_read_file(CkApp* app, const char* app_data_file, uint8_t** out, size_t* out_len) {
    bool ok = false;
    *out = NULL;
    *out_len = 0;
    FuriString* path = ck_app_data_path(app, app_data_file);
    File* file = storage_file_alloc(app->storage);

    if(storage_file_open(file, furi_string_get_cstr(path), FSAM_READ, FSOM_OPEN_EXISTING)) {
        uint64_t size = storage_file_size(file);
        if(size <= CK_MAX_VAULT_FILE) {
            uint8_t* buf = malloc(size ? size : 1);
            if(buf) {
                size_t read = storage_file_read(file, buf, size);
                if(read == size) {
                    *out = buf;
                    *out_len = read;
                    ok = true;
                } else {
                    free(buf);
                }
            }
        }
    }

    storage_file_close(file);
    storage_file_free(file);
    furi_string_free(path);
    return ok;
}

static bool ck_load_plaintext_entries(CkApp* app) {
    uint8_t* raw = NULL;
    size_t len = 0;
    bool ok = false;

    if(ck_read_file(app, CK_PLAINTEXT_FILE, &raw, &len) && len < CK_MAX_VAULT_FILE) {
        char* buf = malloc(len + 1);
        if(buf) {
            memcpy(buf, raw, len);
            buf[len] = '\0';
            ok = ck_parse_entries(app, buf);
            ck_secure_zero(buf, len);
            free(buf);
        }
    }

    if(raw) {
        ck_secure_zero(raw, len);
        free(raw);
    }
    return ok;
}

static bool ck_serialize_entries(CkApp* app, uint8_t** out, size_t* out_len) {
    return ck_vault_store_serialize(&app->vault, out, out_len);
}

/* Per-device secret: the enclave's unique key encrypts a salt-bound challenge.
 * It never leaves the Flipper, so a copied SD card alone cannot be brute-forced. */
static bool ck_device_secret(const uint8_t salt[CK_VC_SALT_LEN], uint8_t out[32]) {
    static const uint8_t iv[16] = {
        'C', 'K', '4', '2', 'X', '-', 'P', 'V', '-', 'd', 'e', 'v', 'i', 'c', 'e', '2'};
    uint8_t challenge[32];
    bool ok = false;
    ck_vc_device_challenge(salt, challenge);
    if(furi_hal_crypto_enclave_ensure_key(FURI_HAL_CRYPTO_ENCLAVE_UNIQUE_KEY_SLOT) &&
       furi_hal_crypto_enclave_load_key(FURI_HAL_CRYPTO_ENCLAVE_UNIQUE_KEY_SLOT, iv)) {
        ok = furi_hal_crypto_encrypt(challenge, out, sizeof(challenge));
        furi_hal_crypto_enclave_unload_key(FURI_HAL_CRYPTO_ENCLAVE_UNIQUE_KEY_SLOT);
    }
    ck_secure_zero(challenge, sizeof(challenge));
    if(!ok) ck_secure_zero(out, 32);
    return ok;
}

static bool ck_keyblock_kek(
    const char* pin,
    const CkVaultKeyBlock* block,
    uint8_t kek[CK_VC_KEY_LEN]) {
    uint8_t device[32];
    bool bound = block->flags & CK_VC_FLAG_DEVICE_BOUND;
    if(bound && !ck_device_secret(block->salt, device)) return false;
    uint32_t started = furi_get_tick();
    ck_vc_kek(pin, block, bound ? device : NULL, kek);
    FURI_LOG_I(CK_TAG, "KDF %lu rounds: %lu ms", block->iterations, furi_get_tick() - started);
    ck_secure_zero(device, sizeof(device));
    return true;
}

/* Wraps the current data key under a fresh PIN key. The data key itself never
 * changes, so fido2.pv1 (encrypted with it) keeps opening across PIN changes. */
static bool ck_seal_vault_key(CkApp* app, const char* pin) {
    CkVaultKeyBlock block;
    uint8_t kek[CK_VC_KEY_LEN];
    uint8_t prefix[CK_VC_V2_KEYBLOCK_LEN];
    bool ok = false;

    memset(&block, 0, sizeof(block));
    block.iterations = CK_KDF_ITERATIONS;
    block.flags = CK_VC_FLAG_DEVICE_BOUND;
    furi_hal_random_fill_buf(block.salt, CK_VC_SALT_LEN);
    furi_hal_random_fill_buf(block.wrap_nonce, CK_VC_NONCE_LEN);
    ck_vc_write_keyblock(&block, prefix);

    if(ck_keyblock_kek(pin, &block, kek)) {
        ok = furi_hal_crypto_gcm_encrypt_and_tag(
                 kek,
                 block.wrap_nonce,
                 prefix,
                 CK_VC_V2_PREFIX_LEN,
                 app->vault_key,
                 block.wrapped_key,
                 CK_VC_KEY_LEN,
                 block.wrap_tag) == FuriHalCryptoGCMStateOk;
    }
    if(ok) app->keyblock = block;

    ck_secure_zero(kek, sizeof(kek));
    ck_secure_zero(&block, sizeof(block));
    return ok;
}

static bool ck_decrypt_vault(
    CkApp* app,
    const uint8_t key[CK_VC_KEY_LEN],
    const uint8_t* aad,
    size_t aad_length,
    const uint8_t* file,
    size_t file_length,
    size_t header_length) {
    const uint8_t* nonce = file + header_length - CK_VC_NONCE_LEN - CK_VC_TAG_LEN;
    const uint8_t* tag = nonce + CK_VC_NONCE_LEN;
    size_t cipher_length = file_length - header_length;
    uint8_t* plain = malloc(cipher_length + 1);
    if(!plain) return false;

    bool ok = furi_hal_crypto_gcm_decrypt_and_verify(
                  key, nonce, aad, aad_length, file + header_length, plain, cipher_length, tag) ==
              FuriHalCryptoGCMStateOk;
    if(ok) {
        plain[cipher_length] = '\0';
        ok = ck_parse_entries(app, (char*)plain);
    }
    ck_secure_zero(plain, cipher_length + 1);
    free(plain);
    return ok;
}

static bool ck_load_encrypted_entries(CkApp* app, const char* pin) {
    uint8_t* file_buf = NULL;
    size_t file_len = 0;
    bool ok = false;
    uint8_t key[CK_VC_KEY_LEN];
    uint8_t kek[CK_VC_KEY_LEN];
    CkVaultKeyBlock block;
    memset(&block, 0, sizeof(block));

    if(!ck_read_file(app, CK_VAULT_FILE, &file_buf, &file_len)) return false;
    CkVaultFormat format = ck_vc_detect(file_buf, file_len);

    if(format == CkVaultFormatV2) {
        if(!ck_vc_parse_keyblock(file_buf, file_len, &block)) goto cleanup;
        if(!ck_keyblock_kek(pin, &block, kek)) goto cleanup;
        if(furi_hal_crypto_gcm_decrypt_and_verify(
               kek,
               block.wrap_nonce,
               file_buf,
               CK_VC_V2_PREFIX_LEN,
               block.wrapped_key,
               key,
               CK_VC_KEY_LEN,
               block.wrap_tag) != FuriHalCryptoGCMStateOk)
            goto cleanup;
        ok = ck_decrypt_vault(
            app, key, file_buf, CK_VC_V2_KEYBLOCK_LEN, file_buf, file_len, CK_VC_V2_HDR_LEN);
    } else if(format == CkVaultFormatV1) {
        ck_vc_legacy_kdf(pin, file_buf + CK_VC_MAGIC_LEN, key);
        ok = ck_decrypt_vault(
            app, key, ck_vc_magic_v1, CK_VC_MAGIC_LEN, file_buf, file_len, CK_VC_V1_HDR_LEN);
    }
    if(!ok) goto cleanup;

    memcpy(app->vault_key, key, CK_VC_KEY_LEN);
    app->keyblock = block;
    app->vault_format = format;
    app->unlocked = true;

cleanup:
    ck_secure_zero(key, sizeof(key));
    ck_secure_zero(kek, sizeof(kek));
    ck_secure_zero(&block, sizeof(block));
    if(file_buf) {
        ck_secure_zero(file_buf, file_len);
        free(file_buf);
    }
    return ok;
}

/* Always writes v2, to a temp file first, so a pulled cable never truncates the vault. */
static bool ck_save_entries(CkApp* app) {
    if(!app->unlocked || app->vault_format != CkVaultFormatV2) return false;

    uint8_t* plain = NULL;
    uint8_t* cipher = NULL;
    size_t plain_len = 0;
    uint8_t keyblock[CK_VC_V2_KEYBLOCK_LEN];
    uint8_t nonce[CK_VC_NONCE_LEN];
    uint8_t tag[CK_VC_TAG_LEN];
    bool ok = false;

    if(!ck_serialize_entries(app, &plain, &plain_len)) return false;
    cipher = malloc(plain_len ? plain_len : 1);
    if(!cipher) goto cleanup;

    ck_vc_write_keyblock(&app->keyblock, keyblock);
    furi_hal_random_fill_buf(nonce, CK_VC_NONCE_LEN);
    FuriHalCryptoGCMState state = furi_hal_crypto_gcm_encrypt_and_tag(
        app->vault_key, nonce, keyblock, sizeof(keyblock), plain, cipher, plain_len, tag);
    if(state != FuriHalCryptoGCMStateOk) goto cleanup;

    FuriString* temp = ck_app_data_path(app, CK_VAULT_TEMP_FILE);
    FuriString* path = ck_app_data_path(app, CK_VAULT_FILE);
    File* file = storage_file_alloc(app->storage);
    if(storage_file_open(file, furi_string_get_cstr(temp), FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
        ok = storage_file_write(file, keyblock, sizeof(keyblock)) == sizeof(keyblock);
        ok = ok && storage_file_write(file, nonce, CK_VC_NONCE_LEN) == CK_VC_NONCE_LEN;
        ok = ok && storage_file_write(file, tag, CK_VC_TAG_LEN) == CK_VC_TAG_LEN;
        if(plain_len) ok = ok && storage_file_write(file, cipher, plain_len) == plain_len;
        if(ok) ok = storage_file_sync(file);
    }
    storage_file_close(file);
    storage_file_free(file);
    if(ok) {
        ok = storage_common_rename(
                 app->storage, furi_string_get_cstr(temp), furi_string_get_cstr(path)) == FSE_OK;
    } else {
        storage_common_remove(app->storage, furi_string_get_cstr(temp));
    }
    furi_string_free(temp);
    furi_string_free(path);

cleanup:
    if(plain) {
        ck_secure_zero(plain, plain_len);
        free(plain);
    }
    if(cipher) {
        ck_secure_zero(cipher, plain_len);
        free(cipher);
    }
    ck_secure_zero(nonce, sizeof(nonce));
    ck_secure_zero(tag, sizeof(tag));
    return ok;
}

static void ck_submenu_callback(void* context, uint32_t index) {
    CkApp* app = context;
    view_dispatcher_send_custom_event(app->dispatcher, index);
}

static void ck_text_input_callback(void* context) {
    CkApp* app = context;
    view_dispatcher_send_custom_event(app->dispatcher, CkEventTextDone);
}

static void ck_widget_button_callback(GuiButtonType result, InputType type, void* context) {
    if(type != InputTypeShort) return;
    CkApp* app = context;
    if(result == GuiButtonTypeLeft) {
        view_dispatcher_send_custom_event(app->dispatcher, CkEventWidgetBack);
    } else if(result == GuiButtonTypeCenter) {
        view_dispatcher_send_custom_event(app->dispatcher, CkEventWidgetEdit);
    } else if(result == GuiButtonTypeRight) {
        view_dispatcher_send_custom_event(app->dispatcher, CkEventWidgetInject);
    }
}

static void ck_dialog_callback(DialogExResult result, void* context) {
    CkApp* app = context;
    if(result == DialogExResultRight) {
        view_dispatcher_send_custom_event(app->dispatcher, CkEventDialogRight);
    } else if(result == DialogExResultLeft) {
        view_dispatcher_send_custom_event(app->dispatcher, CkEventDialogLeft);
    }
}

static bool ck_custom_event_callback(void* context, uint32_t event) {
    ck_handle_event(context, event);
    return true;
}

static bool ck_navigation_callback(void* context) {
    CkApp* app = context;
    if(app->dialog_purpose == CkDialogFido2Presence &&
       ck_fido2_service_presence_pending(app->fido2_service)) {
        ck_fido2_service_answer_presence(app->fido2_service, false);
        ck_stop_fido2(app);
        ck_show_main(app);
        return true;
    }
    if(app->security_key_view) {
        ck_stop_fido2(app);
        ck_show_main(app);
        return true;
    }
    if(app->mac_setup_view) {
        if(app->mac_setup_keys_sent)
            ck_finish_mac_keyboard_setup(app);
        else {
            ck_stop_mac_keyboard_setup(app);
            ck_show_main(app);
        }
        return true;
    }
    if(!app->unlocked || app->upgrading) {
        view_dispatcher_stop(app->dispatcher);
        return true;
    }
    if(app->current_view == CkViewMain && app->menu_mode == CkMenuModeMain) {
        view_dispatcher_stop(app->dispatcher);
    } else {
        ck_show_main(app);
    }
    return true;
}

static void ck_show_main(CkApp* app) {
    app->security_key_view = false;
    app->mac_setup_view = false;
    app->menu_mode = CkMenuModeMain;
    app->selected = -1;
    app->editing_entry = false;
    submenu_reset(app->submenu);
    submenu_set_header(app->submenu, "PāSSVΛŭLƬ");
    submenu_add_item(app->submenu, "+ Add New Password", CkEventAdd, ck_submenu_callback, app);
    submenu_add_item(app->submenu, "FIDO2 Security Key", CkEventSecurityKey, ck_submenu_callback, app);
    submenu_add_item(app->submenu, "HiveKey", CkEventHiveKey, ck_submenu_callback, app);
    submenu_add_item(
        app->submenu,
        app->mac_hid_active ? "macOS HID Active" : "macOS Keyboard Setup",
        CkEventMacKeyboardSetup,
        ck_submenu_callback,
        app);
    submenu_add_item(app->submenu, "About / ck42x.com", CkEventAbout, ck_submenu_callback, app);
    for(size_t i = 0; i < app->vault.count; i++) {
        submenu_add_item(
            app->submenu,
            app->vault.entries[i].account,
            CkEventSavedBase + (uint32_t)i,
            ck_submenu_callback,
            app);
    }
    app->current_view = CkViewMain;
    view_dispatcher_switch_to_view(app->dispatcher, CkViewMain);
}

static void ck_show_generate_or_custom(CkApp* app) {
    app->menu_mode = CkMenuModeGenerateOrCustom;
    submenu_reset(app->submenu);
    submenu_set_header(app->submenu, "Password Source");
    if(app->editing_entry) {
        submenu_add_item(
            app->submenu,
            "Keep Existing",
            CkEventChooseKeepExisting,
            ck_submenu_callback,
            app);
    }
    submenu_add_item(
        app->submenu, "Generate Password", CkEventChooseGenerate, ck_submenu_callback, app);
    submenu_add_item(app->submenu, "Enter Custom", CkEventChooseCustom, ck_submenu_callback, app);
    app->current_view = CkViewMain;
    view_dispatcher_switch_to_view(app->dispatcher, CkViewMain);
}

static void ck_show_preset_menu(CkApp* app) {
    app->menu_mode = CkMenuModePreset;
    submenu_reset(app->submenu);
    submenu_set_header(app->submenu, "Requirement Preset");
    submenu_add_item(
        app->submenu, "Memorable 16+ mix", CkEventPresetMemorable, ck_submenu_callback, app);
    submenu_add_item(
        app->submenu, "Strict 16+ A/a/0/!", CkEventPresetStrict, ck_submenu_callback, app);
    submenu_add_item(
        app->submenu, "Long 20+ passphrase", CkEventPresetLong, ck_submenu_callback, app);
    submenu_add_item(
        app->submenu, "No special char", CkEventPresetNoSymbol, ck_submenu_callback, app);
    app->current_view = CkViewMain;
    view_dispatcher_switch_to_view(app->dispatcher, CkViewMain);
}

static void ck_show_text_input(CkApp* app, CkInputStage stage, const char* header, char* initial) {
    app->input_stage = stage;
    text_input_reset(app->text_input);
    memset(app->input, 0, sizeof(app->input));
    if(initial) ck_copy(app->input, sizeof(app->input), initial);
    text_input_set_header_text(app->text_input, header);
    text_input_set_minimum_length(
        app->text_input,
        stage == CkInputUnlockPin                                ? CK_VC_LEGACY_PIN_MIN_LEN :
        (stage == CkInputNewPin || stage == CkInputConfirmPin) ? CK_VC_PIN_MIN_LEN :
                                                                  1);
    text_input_set_result_callback(
        app->text_input, ck_text_input_callback, app, app->input, sizeof(app->input), false);
    app->current_view = CkViewTextInput;
    view_dispatcher_switch_to_view(app->dispatcher, CkViewTextInput);
}

static void ck_show_entry_widget(CkApp* app) {
    if(app->selected < 0 || (size_t)app->selected >= app->vault.count) {
        ck_show_main(app);
        return;
    }
    CkVaultEntry* e = &app->vault.entries[app->selected];
    char text[320];
    snprintf(
        text,
        sizeof(text),
        "\e#%s\n\e#User: %s\n\e*Pass: %s\e*\n\nRight = HID type password",
        e->account,
        e->username,
        e->password);

    widget_reset(app->widget);
    widget_add_text_scroll_element(app->widget, 0, 0, 128, 52, text);
    widget_add_button_element(
        app->widget, GuiButtonTypeLeft, "Back", ck_widget_button_callback, app);
    widget_add_button_element(
        app->widget, GuiButtonTypeCenter, "Edit", ck_widget_button_callback, app);
    widget_add_button_element(
        app->widget, GuiButtonTypeRight, "Inject", ck_widget_button_callback, app);
    app->current_view = CkViewWidget;
    view_dispatcher_switch_to_view(app->dispatcher, CkViewWidget);
}

static void ck_begin_edit(CkApp* app) {
    if(app->selected < 0 || (size_t)app->selected >= app->vault.count) return;
    app->editing_entry = true;
    app->draft = app->vault.entries[app->selected];
    ck_show_text_input(app, CkInputAccount, "Name", app->draft.account);
}

static void ck_show_save_dialog(CkApp* app) {
    char text[240];
    snprintf(
        text,
        sizeof(text),
        "Acct: %s\nUser: %s\nPass: %s",
        app->draft.account,
        app->draft.username,
        app->draft.password);
    app->dialog_purpose = CkDialogSave;
    dialog_ex_reset(app->dialog);
    dialog_ex_set_context(app->dialog, app);
    dialog_ex_set_result_callback(app->dialog, ck_dialog_callback);
    dialog_ex_set_header(
        app->dialog,
        app->editing_entry ? "Confirm Changes?" : "Confirm Entry?",
        64,
        6,
        AlignCenter,
        AlignTop);
    dialog_ex_set_text(app->dialog, text, 4, 18, AlignLeft, AlignTop);
    dialog_ex_set_left_button_text(app->dialog, "No");
    dialog_ex_set_right_button_text(app->dialog, "Enter");
    app->current_view = CkViewDialog;
    view_dispatcher_switch_to_view(app->dispatcher, CkViewDialog);
}

static void ck_show_inject_confirm(CkApp* app) {
    if(app->selected < 0 || (size_t)app->selected >= app->vault.count) {
        ck_show_main(app);
        return;
    }
    app->dialog_purpose = CkDialogInjectConfirm;
    dialog_ex_reset(app->dialog);
    dialog_ex_set_context(app->dialog, app);
    dialog_ex_set_result_callback(app->dialog, ck_dialog_callback);
    dialog_ex_set_header(app->dialog, "HID Inject?", 64, 8, AlignCenter, AlignTop);
    dialog_ex_set_text(
        app->dialog,
        "Focus the password field.\nRight types password only.\nLeft cancels.",
        4,
        20,
        AlignLeft,
        AlignTop);
    dialog_ex_set_left_button_text(app->dialog, "Cancel");
    dialog_ex_set_right_button_text(app->dialog, "Type");
    app->current_view = CkViewDialog;
    view_dispatcher_switch_to_view(app->dispatcher, CkViewDialog);
}

static void ck_show_status(CkApp* app, const char* header, const char* message) {
    widget_reset(app->widget);
    widget_add_string_element(app->widget, 64, 8, AlignCenter, AlignTop, FontPrimary, header);
    widget_add_text_box_element(
        app->widget, 4, 20, 120, 30, AlignCenter, AlignCenter, message, false);
    widget_add_button_element(
        app->widget, GuiButtonTypeLeft, "Back", ck_widget_button_callback, app);
    app->current_view = CkViewWidget;
    view_dispatcher_switch_to_view(app->dispatcher, CkViewWidget);
}

static void ck_show_about(CkApp* app) {
    widget_reset(app->widget);
    widget_add_string_element(
        app->widget, 64, 6, AlignCenter, AlignTop, FontPrimary, "CK42X PassVault");
    widget_add_text_box_element(
        app->widget,
        4,
        20,
        120,
        32,
        AlignCenter,
        AlignCenter,
        "Password vault tool\nBuild. Code. Transmute.\nck42x.com",
        false);
    widget_add_button_element(
        app->widget, GuiButtonTypeLeft, "Back", ck_widget_button_callback, app);
    app->current_view = CkViewWidget;
    view_dispatcher_switch_to_view(app->dispatcher, CkViewWidget);
}

static void ck_show_security_key(CkApp* app) {
    if(!app->fido2_service) {
        app->fido2_service =
            ck_fido2_service_alloc(app->storage, app->vault_key, app->dispatcher);
    }
    if(app->fido2_service)
        ck_fido2_service_set_hivekey(app->fido2_service, app->hivekey_mode);
    if(!app->fido2_service || !ck_fido2_service_start(app->fido2_service)) {
        ck_show_status(app, "FIDO2 Failed", "Could not start\nUSB security key.");
        return;
    }
    widget_reset(app->widget);
    widget_add_string_element(
        app->widget,
        64,
        6,
        AlignCenter,
        AlignTop,
        FontPrimary,
        app->hivekey_mode ? "HiveKey Armed" : "CK42X FIDO2");
    widget_add_text_box_element(
        app->widget,
        4,
        20,
        120,
        32,
        AlignCenter,
        AlignCenter,
        app->hivekey_mode ? "Plug in: unlock\nUnplug: lock\nBack also locks" :
                            "Ready / waiting\nExperimental runtime\nHardware proof pending",
        false);
    widget_add_button_element(
        app->widget, GuiButtonTypeLeft, "Back", ck_widget_button_callback, app);
    widget_add_button_element(
        app->widget, GuiButtonTypeRight, "Stop", ck_widget_button_callback, app);
    app->security_key_view = true;
    app->current_view = CkViewWidget;
    view_dispatcher_switch_to_view(app->dispatcher, CkViewWidget);
}

static void ck_show_hivekey(CkApp* app) {
    app->hivekey_mode = true;
    ck_show_security_key(app);
}

static void ck_show_fido2_presence(CkApp* app) {
    if(!ck_fido2_service_presence_pending(app->fido2_service)) return;
    app->dialog_purpose = CkDialogFido2Presence;
    dialog_ex_reset(app->dialog);
    dialog_ex_set_context(app->dialog, app);
    dialog_ex_set_result_callback(app->dialog, ck_dialog_callback);
    dialog_ex_set_header(app->dialog, "FIDO2 Request", 64, 7, AlignCenter, AlignTop);
    dialog_ex_set_text(
        app->dialog,
        "Approve presence?\nCheck the requesting site.\nTimes out in 30 seconds.",
        4,
        20,
        AlignLeft,
        AlignTop);
    dialog_ex_set_left_button_text(app->dialog, "Deny");
    dialog_ex_set_right_button_text(app->dialog, "Approve");
    app->security_key_view = true;
    app->current_view = CkViewDialog;
    view_dispatcher_switch_to_view(app->dispatcher, CkViewDialog);
}

static void ck_stop_fido2(CkApp* app) {
    if(!app->fido2_service) return;
    if(ck_fido2_service_presence_pending(app->fido2_service))
        ck_fido2_service_answer_presence(app->fido2_service, false);
    ck_fido2_service_stop(app->fido2_service);
    app->security_key_view = false;
}

static void ck_stop_mac_keyboard_setup(CkApp* app) {
    if(!app->mac_setup_view && !app->mac_hid_active) return;
    furi_hal_hid_kb_release_all();
    if(app->mac_previous_usb && app->mac_previous_usb != &usb_hid) {
        furi_hal_usb_set_config(app->mac_previous_usb, NULL);
    }
    app->mac_previous_usb = NULL;
    app->mac_setup_view = false;
    app->mac_setup_keys_sent = false;
    app->mac_hid_active = false;
}

static void ck_finish_mac_keyboard_setup(CkApp* app) {
    if(!app->mac_setup_view || !app->mac_setup_keys_sent) return;
    app->mac_setup_view = false;
    app->mac_setup_keys_sent = false;
    app->mac_hid_active = true;
    ck_show_main(app);
}

static void ck_show_mac_keyboard_setup(CkApp* app) {
    if(app->mac_hid_active) {
        ck_show_status(
            app, "macOS HID Active", "Inject without reconnect.\nExit app restores USB.");
        return;
    }

    app->mac_previous_usb = furi_hal_usb_get_config();
    if(app->mac_previous_usb != &usb_hid) {
        if(!furi_hal_usb_set_config(&usb_hid, NULL)) {
            app->mac_previous_usb = NULL;
            ck_show_status(app, "macOS Setup Failed", "Could not start\nUSB keyboard mode.");
            return;
        }
        furi_delay_ms(1200);
    }
    if(!furi_hal_hid_is_connected()) {
        if(app->mac_previous_usb && app->mac_previous_usb != &usb_hid) {
            furi_hal_usb_set_config(app->mac_previous_usb, NULL);
        }
        app->mac_previous_usb = NULL;
        ck_show_status(app, "Mac Not Found", "Connect USB, then\ntry setup again.");
        return;
    }

    app->mac_setup_view = true;
    app->mac_setup_keys_sent = false;
    widget_reset(app->widget);
    widget_add_string_element(
        app->widget, 64, 6, AlignCenter, AlignTop, FontPrimary, "macOS Keyboard Setup");
    widget_add_text_box_element(
        app->widget,
        4,
        20,
        120,
        30,
        AlignCenter,
        AlignCenter,
        "On Mac click Continue.\nThen press Send here.",
        false);
    widget_add_button_element(
        app->widget, GuiButtonTypeLeft, "Back", ck_widget_button_callback, app);
    widget_add_button_element(
        app->widget, GuiButtonTypeRight, "Send", ck_widget_button_callback, app);
    app->current_view = CkViewWidget;
    view_dispatcher_switch_to_view(app->dispatcher, CkViewWidget);
}

static void ck_send_mac_ansi_keys(CkApp* app) {
    if(!app->mac_setup_view || !furi_hal_hid_is_connected()) {
        ck_stop_mac_keyboard_setup(app);
        ck_show_status(app, "Mac Disconnected", "Reconnect USB and\nrun setup again.");
        return;
    }

    furi_hal_hid_kb_press(HID_KEYBOARD_Z);
    furi_delay_ms(80);
    furi_hal_hid_kb_release_all();
    furi_delay_ms(700);
    furi_hal_hid_kb_press(HID_KEYBOARD_SLASH);
    furi_delay_ms(80);
    furi_hal_hid_kb_release_all();
    furi_delay_ms(700);
    app->mac_setup_keys_sent = true;

    ck_show_status(
        app,
        "ANSI Keys Sent",
        "Choose ANSI, then Back.\nHID stays active.");
}

static bool ck_hid_type_string(const char* text) {
    for(const char* p = text; *p; p++) {
        uint16_t key = HID_ASCII_TO_KEY(*p);
        if(key == HID_KEYBOARD_NONE) continue;
        if(!furi_hal_hid_kb_press(key)) return false;
        furi_delay_ms(18);
        furi_hal_hid_kb_release_all();
        furi_delay_ms(12);
    }
    return true;
}

static bool ck_hid_wait_connected(uint32_t timeout_ms) {
    for(uint32_t waited = 0; waited < timeout_ms; waited += CK_HID_POLL_MS) {
        if(furi_hal_hid_is_connected()) return true;
        furi_delay_ms(CK_HID_POLL_MS);
    }
    return furi_hal_hid_is_connected();
}

static void ck_restore_usb(CkApp* app) {
    if(app->previous_usb && app->previous_usb != &usb_hid) {
        furi_hal_usb_set_config(app->previous_usb, NULL);
    }
}

/* One USB HID session: waits for the host, types text, then restores USB. */
static CkInjectResult ck_hid_session(CkApp* app, const char* text) {
    app->previous_usb = furi_hal_usb_get_config();
    bool switched = app->previous_usb != &usb_hid;
    if(switched && !furi_hal_usb_set_config(&usb_hid, NULL)) return CkInjectNoSwitch;

    // The host must enumerate the keyboard before any key lands; through a hub that takes ~1 s.
    if(!ck_hid_wait_connected(CK_HID_CONNECT_TIMEOUT_MS)) {
        ck_restore_usb(app);
        return CkInjectNoHost;
    }
    // Enumeration done is not input ready: udev hooks (input-remapper autoload) delay the
    // compositor seeing a new keyboard by up to ~1.3 s on Linux, and keys sent before that vanish.
    if(switched) furi_delay_ms(CK_HID_HOST_SETTLE_MS);

    bool typed = ck_hid_type_string(text);
    furi_hal_hid_kb_release_all();
    furi_delay_ms(CK_HID_RELEASE_HOLD_MS);

    ck_restore_usb(app);
    return typed ? CkInjectOk : CkInjectDropped;
}

static CkInjectResult ck_inject_selected(CkApp* app) {
    if(app->selected < 0 || (size_t)app->selected >= app->vault.count) return CkInjectNoSwitch;
    return ck_hid_session(app, app->vault.entries[app->selected].password);
}

static void ck_clear_pins(CkApp* app) {
    ck_secure_zero(app->input, sizeof(app->input));
    ck_secure_zero(app->pending_pin, sizeof(app->pending_pin));
}

static void ck_lock_out(CkApp* app, const char* header, const char* message) {
    app->unlocked = false;
    app->upgrading = false;
    ck_secure_zero(app->vault_key, sizeof(app->vault_key));
    ck_secure_zero(&app->keyblock, sizeof(app->keyblock));
    ck_vault_store_reset(&app->vault);
    ck_show_status(app, header, message);
}

static void ck_begin_auth(CkApp* app) {
    app->unlocked = false;
    app->upgrading = false;
    ck_vault_store_reset(&app->vault);
    if(ck_file_exists(app, CK_VAULT_FILE)) {
        ck_show_text_input(app, CkInputUnlockPin, "Enter Master PIN", NULL);
    } else {
        ck_show_text_input(app, CkInputNewPin, "Set PIN: 6+ chars", NULL);
    }
}

static bool ck_create_vault(CkApp* app, const char* pin) {
    bool had_plaintext = ck_file_exists(app, CK_PLAINTEXT_FILE);
    furi_hal_random_fill_buf(app->vault_key, CK_VC_KEY_LEN);
    ck_vault_store_reset(&app->vault);
    if(!ck_seal_vault_key(app, pin)) {
        ck_lock_out(app, "Setup Failed", "Secure enclave\nunavailable.");
        return false;
    }
    app->vault_format = CkVaultFormatV2;
    app->unlocked = true;

    if(had_plaintext && !ck_load_plaintext_entries(app)) {
        ck_lock_out(app, "Migration Failed", "Plaintext vault\nwas not imported.");
        return false;
    }
    if(!ck_save_entries(app)) {
        ck_lock_out(app, "Setup Failed", "Could not write\nencrypted vault.");
        return false;
    }
    if(had_plaintext) ck_remove_file(app, CK_PLAINTEXT_FILE);
    return true;
}

/* v1 -> v2 in place: same data key and entries, new key block. */
static bool ck_upgrade_vault(CkApp* app, const char* pin) {
    CkVaultFormat previous = app->vault_format;
    app->vault_format = CkVaultFormatV2;
    if(ck_seal_vault_key(app, pin) && ck_save_entries(app)) {
        app->upgrading = false;
        return true;
    }
    app->vault_format = previous;
    ck_lock_out(app, "Upgrade Failed", "Old vault kept.\nOpen it to retry.");
    return false;
}

static void ck_handle_new_pin(CkApp* app) {
    if(!ck_vc_pin_ok_for_new(app->input)) {
        ck_clear_pins(app);
        ck_show_text_input(app, CkInputNewPin, "PIN: 6+ chars", NULL);
        return;
    }
    ck_copy(app->pending_pin, sizeof(app->pending_pin), app->input);
    ck_secure_zero(app->input, sizeof(app->input));
    ck_show_text_input(app, CkInputConfirmPin, "Confirm PIN", NULL);
}

static void ck_handle_confirm_pin(CkApp* app) {
    if(strcmp(app->input, app->pending_pin) != 0) {
        ck_clear_pins(app);
        ck_show_text_input(app, CkInputNewPin, "PINs differ - retry", NULL);
        return;
    }
    bool ok = app->upgrading ? ck_upgrade_vault(app, app->pending_pin) :
                               ck_create_vault(app, app->pending_pin);
    ck_clear_pins(app);
    if(ok) ck_show_main(app);
}

static void ck_handle_unlock_pin(CkApp* app) {
    if(!ck_load_encrypted_entries(app, app->input)) {
        ck_clear_pins(app);
        ck_show_text_input(app, CkInputUnlockPin, "PIN Incorrect - Retry", NULL);
        return;
    }
    if(app->vault_format == CkVaultFormatV1) {
        if(ck_vc_pin_ok_for_new(app->input)) {
            bool ok = ck_upgrade_vault(app, app->input);
            ck_clear_pins(app);
            if(ok) ck_show_main(app);
            return;
        }
        app->upgrading = true;
        ck_clear_pins(app);
        ck_show_text_input(app, CkInputNewPin, "New PIN: 6+ chars", NULL);
        return;
    }
    ck_clear_pins(app);
    ck_show_main(app);
}

static void ck_handle_text_done(CkApp* app) {
    if(app->input_stage == CkInputNewPin) {
        ck_handle_new_pin(app);
        return;
    } else if(app->input_stage == CkInputConfirmPin) {
        ck_handle_confirm_pin(app);
        return;
    } else if(app->input_stage == CkInputUnlockPin) {
        ck_handle_unlock_pin(app);
        return;
    }

    ck_sanitize(app->input);
    if(app->input_stage == CkInputAccount) {
        ck_copy(app->draft.account, sizeof(app->draft.account), app->input);
        ck_show_text_input(app, CkInputUsername, "Username", app->draft.username);
    } else if(app->input_stage == CkInputUsername) {
        ck_copy(app->draft.username, sizeof(app->draft.username), app->input);
        ck_show_generate_or_custom(app);
    } else if(app->input_stage == CkInputCustomPassword) {
        ck_copy(app->draft.password, sizeof(app->draft.password), app->input);
        ck_show_save_dialog(app);
    }
}

static void ck_save_draft(CkApp* app) {
    if(app->editing_entry) {
        if(app->selected < 0 || (size_t)app->selected >= app->vault.count) {
            app->editing_entry = false;
            ck_show_main(app);
            return;
        }
        CkVaultEntry original = app->vault.entries[app->selected];
        app->vault.entries[app->selected] = app->draft;
        if(ck_save_entries(app)) {
            app->editing_entry = false;
            ck_show_entry_widget(app);
        } else {
            app->vault.entries[app->selected] = original;
            ck_show_status(app, "Save Failed", "Original unchanged.");
        }
        ck_secure_zero(&original, sizeof(original));
        return;
    }

    size_t saved_index = app->vault.count;
    if(!ck_vault_store_append(&app->vault, &app->draft)) {
        ck_show_status(app, "Save Failed", "Not enough memory.");
        return;
    }
    bool ok = ck_save_entries(app);
    if(ok) {
        app->selected = (int32_t)saved_index;
        ck_show_entry_widget(app);
    } else {
        app->vault.count--;
        ck_secure_zero(&app->vault.entries[app->vault.count], sizeof(CkVaultEntry));
        ck_show_status(app, "Save Failed", "SD/app data write failed.");
    }
}

static void ck_handle_event(CkApp* app, uint32_t event) {
    if(!app->unlocked) {
        if(event == CkEventWidgetBack) view_dispatcher_stop(app->dispatcher);
        if(event != CkEventTextDone) return;
    }

    if(event == CkEventAdd) {
        app->editing_entry = false;
        memset(&app->draft, 0, sizeof(app->draft));
        ck_show_text_input(app, CkInputAccount, "Name", NULL);
    } else if(event == CkEventSecurityKey) {
        app->hivekey_mode = false;
        ck_show_security_key(app);
    } else if(event == CkEventMacKeyboardSetup) {
        ck_show_mac_keyboard_setup(app);
    } else if(event == CkEventHiveKey) {
        ck_show_hivekey(app);
    } else if(event == CkEventAbout) {
        ck_show_about(app);
    } else if(event >= CkEventSavedBase && event < CkFido2ServiceEventPresence) {
        uint32_t idx = event - CkEventSavedBase;
        if(idx < app->vault.count) {
            app->selected = (int32_t)idx;
            ck_show_entry_widget(app);
        }
    } else if(event == CkEventTextDone) {
        ck_handle_text_done(app);
    } else if(event == CkEventChooseGenerate) {
        ck_show_preset_menu(app);
    } else if(event == CkEventChooseKeepExisting) {
        if(app->editing_entry) ck_show_save_dialog(app);
    } else if(event == CkEventChooseCustom) {
        if(app->editing_entry)
            ck_show_text_input(
                app, CkInputCustomPassword, "Custom Password", app->draft.password);
        else
            ck_show_text_input(app, CkInputCustomPassword, "Custom Password", NULL);
    } else if(
        event == CkEventPresetMemorable || event == CkEventPresetStrict ||
        event == CkEventPresetLong || event == CkEventPresetNoSymbol) {
        CkPreset preset = CkPresetMemorable;
        if(event == CkEventPresetStrict) preset = CkPresetStrict;
        if(event == CkEventPresetLong) preset = CkPresetLong;
        if(event == CkEventPresetNoSymbol) preset = CkPresetNoSymbol;
        ck_generate_password(preset, app->draft.password, sizeof(app->draft.password));
        ck_make_password_unique(app, app->draft.password, sizeof(app->draft.password));
        ck_show_save_dialog(app);
    } else if(event == CkEventWidgetBack) {
        if(app->mac_setup_view) {
            if(app->mac_setup_keys_sent)
                ck_finish_mac_keyboard_setup(app);
            else {
                ck_stop_mac_keyboard_setup(app);
                ck_show_main(app);
            }
        } else if(app->security_key_view) {
            ck_stop_fido2(app);
            ck_show_main(app);
        } else if(app->unlocked)
            ck_show_main(app);
        else
            ck_begin_auth(app);
    } else if(event == CkEventWidgetInject) {
        if(app->mac_setup_view) {
            ck_send_mac_ansi_keys(app);
        } else if(app->security_key_view) {
            ck_stop_fido2(app);
            ck_show_main(app);
        } else {
            ck_show_inject_confirm(app);
        }
    } else if(event == CkEventWidgetEdit) {
        ck_begin_edit(app);
    } else if(event == CkFido2ServiceEventPresence) {
        ck_show_fido2_presence(app);
    } else if(event == CkFido2ServiceEventPresenceDone) {
        if(app->security_key_view && app->current_view == CkViewDialog &&
           app->dialog_purpose == CkDialogFido2Presence)
            ck_show_security_key(app);
    } else if(event == CkEventDialogLeft) {
        if(app->dialog_purpose == CkDialogFido2Presence) {
            ck_fido2_service_answer_presence(app->fido2_service, false);
            ck_show_security_key(app);
        } else if(app->dialog_purpose == CkDialogInjectConfirm) {
            ck_show_entry_widget(app);
        } else if(app->dialog_purpose == CkDialogSave && app->editing_entry) {
            app->editing_entry = false;
            ck_show_entry_widget(app);
        } else {
            ck_show_main(app);
        }
    } else if(event == CkEventDialogRight) {
        if(app->dialog_purpose == CkDialogSave) {
            ck_save_draft(app);
        } else if(app->dialog_purpose == CkDialogInjectConfirm) {
            CkInjectResult result = ck_inject_selected(app);
            if(result == CkInjectOk)
                ck_show_entry_widget(app);
            else if(result == CkInjectNoHost)
                ck_show_status(app, "Host Not Ready", "Computer never accepted\nthe USB keyboard.");
            else if(result == CkInjectDropped)
                ck_show_status(app, "Typing Cut Off", "Host dropped keys.\nClear field, retry.");
            else
                ck_show_status(app, "HID Failed", "Could not switch USB HID.");
        } else if(app->dialog_purpose == CkDialogFido2Presence) {
            ck_fido2_service_answer_presence(app->fido2_service, true);
            ck_show_security_key(app);
        }
    }
}

static CkApp* ck_app_alloc(void) {
    CkApp* app = malloc(sizeof(CkApp));
    furi_assert(app);
    memset(app, 0, sizeof(CkApp));
    ck_vault_store_init(&app->vault);
    app->selected = -1;

    app->storage = furi_record_open(RECORD_STORAGE);

    app->dispatcher = view_dispatcher_alloc();
    app->submenu = submenu_alloc();
    app->text_input = text_input_alloc();
    app->widget = widget_alloc();
    app->dialog = dialog_ex_alloc();

    view_dispatcher_set_event_callback_context(app->dispatcher, app);
    view_dispatcher_set_custom_event_callback(app->dispatcher, ck_custom_event_callback);
    view_dispatcher_set_navigation_event_callback(app->dispatcher, ck_navigation_callback);

    view_dispatcher_add_view(app->dispatcher, CkViewMain, submenu_get_view(app->submenu));
    view_dispatcher_add_view(
        app->dispatcher, CkViewTextInput, text_input_get_view(app->text_input));
    view_dispatcher_add_view(app->dispatcher, CkViewWidget, widget_get_view(app->widget));
    view_dispatcher_add_view(app->dispatcher, CkViewDialog, dialog_ex_get_view(app->dialog));

    return app;
}

static void ck_app_free(CkApp* app) {
    if(!app) return;
    ck_fido2_service_free(app->fido2_service);
    app->fido2_service = NULL;
    view_dispatcher_remove_view(app->dispatcher, CkViewMain);
    view_dispatcher_remove_view(app->dispatcher, CkViewTextInput);
    view_dispatcher_remove_view(app->dispatcher, CkViewWidget);
    view_dispatcher_remove_view(app->dispatcher, CkViewDialog);
    submenu_free(app->submenu);
    text_input_free(app->text_input);
    widget_free(app->widget);
    dialog_ex_free(app->dialog);
    view_dispatcher_free(app->dispatcher);
    furi_record_close(RECORD_STORAGE);
    ck_secure_zero(app->vault_key, sizeof(app->vault_key));
    ck_secure_zero(&app->keyblock, sizeof(app->keyblock));
    ck_secure_zero(app->pending_pin, sizeof(app->pending_pin));
    ck_secure_zero(app->input, sizeof(app->input));
    ck_secure_zero(&app->draft, sizeof(app->draft));
    ck_vault_store_free(&app->vault);
    free(app);
}

int32_t ck42x_passvault_app(void* p) {
    UNUSED(p);
    FURI_LOG_I(CK_TAG, "Starting CK42X PassVault");

    CkApp* app = ck_app_alloc();
    app->gui = furi_record_open(RECORD_GUI);
    view_dispatcher_attach_to_gui(app->dispatcher, app->gui, ViewDispatcherTypeFullscreen);
    ck_begin_auth(app);
    view_dispatcher_run(app->dispatcher);

    ck_stop_mac_keyboard_setup(app);
    ck_stop_fido2(app);
    furi_record_close(RECORD_GUI);
    ck_app_free(app);
    FURI_LOG_I(CK_TAG, "Stopped CK42X PassVault");
    return 0;
}
