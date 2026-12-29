#include "hid.h"
#include <furi.h>
#include <storage/storage.h>
#include <toolbox/path.h>

#define TAG "HidLayout"

// Flipper's BadUSB keyboard-layout files live here on the SD card. The ~30
// layouts shipped with official firmware (en-US.kl, de-DE.kl, fr-FR.kl, ...)
// are what we read, so the user chooses the same layout their BadUSB uses.
#define HID_LAYOUT_DIR       EXT_PATH("badusb/assets/layouts")
#define HID_LAYOUT_EXTENSION ".kl"

// A ".kl" file is exactly 128 little-endian uint16 entries (256 bytes). This
// matches the firmware's own parser: it reads sizeof(uint16_t[128]) in one go
// and only accepts the file if the full 256 bytes are present.
#define HID_LAYOUT_FILE_SIZE (sizeof(uint16_t) * 128)

// Where we remember the chosen layout path so it survives relaunch.
#define HID_LAYOUT_SETTINGS APP_DATA_PATH("layout.conf")

// Derive a short badge (e.g. "DE", "FR", "US") for the keyboard view from the
// current layout path. BadUSB layout names are "<lang>-<REGION>", so the region
// code after the last '-' is the most recognisable label; fall back to the bare
// file name if there is no '-'.
static void hid_layout_update_badge(Hid* app) {
    if(!app->keyboard_layout_loaded) {
        snprintf(app->keyboard_layout_badge, sizeof(app->keyboard_layout_badge), "US");
        return;
    }

    FuriString* name = furi_string_alloc();
    path_extract_filename(app->keyboard_layout_path, name, true);
    const char* cstr = furi_string_get_cstr(name);
    const char* dash = strrchr(cstr, '-');
    const char* label = (dash != NULL && dash[1] != '\0') ? dash + 1 : cstr;

    size_t i = 0;
    for(; label[i] != '\0' && i < sizeof(app->keyboard_layout_badge) - 1; i++) {
        char c = label[i];
        if(c >= 'a' && c <= 'z') c = (char)(c - 'a' + 'A');
        app->keyboard_layout_badge[i] = c;
    }
    app->keyboard_layout_badge[i] = '\0';
    if(i == 0) {
        snprintf(app->keyboard_layout_badge, sizeof(app->keyboard_layout_badge), "??");
    }

    furi_string_free(name);
}

void hid_layout_reset(Hid* app) {
    furi_assert(app);
    app->keyboard_layout_loaded = false;
    furi_string_reset(app->keyboard_layout_path);
    hid_layout_update_badge(app);
}

bool hid_layout_load(Hid* app, const char* path) {
    furi_assert(app);
    furi_assert(path);

    uint16_t layout[128];
    bool ok = false;

    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);
    if(storage_file_open(file, path, FSAM_READ, FSOM_OPEN_EXISTING)) {
        // Read exactly like the firmware does: the whole table in one call, and
        // only trust it when every byte is there.
        ok = storage_file_read(file, layout, HID_LAYOUT_FILE_SIZE) == HID_LAYOUT_FILE_SIZE;
    }
    storage_file_close(file);
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);

    if(ok) {
        // The file is little-endian uint16 and the MCU is little-endian, so a
        // raw copy preserves each keycode|modifier value as-is.
        memcpy(app->keyboard_layout, layout, HID_LAYOUT_FILE_SIZE);
        app->keyboard_layout_loaded = true;
        furi_string_set(app->keyboard_layout_path, path);
        hid_layout_update_badge(app);
        FURI_LOG_I(TAG, "Loaded layout %s (%s)", path, app->keyboard_layout_badge);
    } else {
        FURI_LOG_W(TAG, "Failed to load layout %s, using US default", path);
        hid_layout_reset(app);
    }

    return ok;
}

void hid_layout_settings_save(Hid* app) {
    furi_assert(app);

    Storage* storage = furi_record_open(RECORD_STORAGE);
    // The per-app data directory may not exist yet on first use.
    storage_common_mkdir(storage, APP_DATA_PATH(""));

    File* file = storage_file_alloc(storage);
    if(storage_file_open(file, HID_LAYOUT_SETTINGS, FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
        // Empty file means "default US layout".
        const char* path =
            app->keyboard_layout_loaded ? furi_string_get_cstr(app->keyboard_layout_path) : "";
        storage_file_write(file, path, strlen(path));
    } else {
        FURI_LOG_W(TAG, "Failed to save layout setting");
    }
    storage_file_close(file);
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
}

void hid_layout_settings_load(Hid* app) {
    furi_assert(app);

    FuriString* path = furi_string_alloc();

    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);
    if(storage_file_open(file, HID_LAYOUT_SETTINGS, FSAM_READ, FSOM_OPEN_EXISTING)) {
        char buffer[256];
        size_t read = storage_file_read(file, buffer, sizeof(buffer) - 1);
        buffer[read] = '\0';
        furi_string_set(path, buffer);
        furi_string_trim(path);
    }
    storage_file_close(file);
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);

    if(furi_string_size(path) > 0) {
        // hid_layout_load falls back to the US default if the file is gone.
        hid_layout_load(app, furi_string_get_cstr(path));
    } else {
        hid_layout_reset(app);
    }

    furi_string_free(path);
}

void hid_layout_select(Hid* app) {
    furi_assert(app);

    Storage* storage = furi_record_open(RECORD_STORAGE);
    bool dir_exists = storage_dir_exists(storage, HID_LAYOUT_DIR);
    furi_record_close(RECORD_STORAGE);

    if(!dir_exists) {
        DialogMessage* message = dialog_message_alloc();
        dialog_message_set_header(message, "No Layouts Found", 64, 3, AlignCenter, AlignTop);
        dialog_message_set_text(
            message,
            "Install Flipper keyboard\nlayouts (.kl) under\nbadusb/assets/layouts",
            64,
            32,
            AlignCenter,
            AlignCenter);
        dialog_message_set_buttons(message, NULL, "OK", NULL);
        dialog_message_show(app->dialogs, message);
        dialog_message_free(message);
        return;
    }

    DialogsFileBrowserOptions options;
    dialog_file_browser_set_basic_options(&options, HID_LAYOUT_EXTENSION, NULL);
    options.base_path = HID_LAYOUT_DIR;
    options.hide_ext = false;

    FuriString* path = furi_string_alloc();
    furi_string_set(
        path,
        app->keyboard_layout_loaded ? furi_string_get_cstr(app->keyboard_layout_path) :
                                      HID_LAYOUT_DIR);

    if(dialog_file_browser_show(app->dialogs, path, path, &options)) {
        hid_layout_load(app, furi_string_get_cstr(path));
        hid_layout_settings_save(app);
        // Release any keys still held on the host before switching modes, then
        // refresh the badge and clear the on-screen modifier state, since the
        // key/modifier semantics differ between the US default and a loaded
        // layout. Safe here because the transport is fully started at runtime.
        hid_hal_keyboard_release_all(app);
        hid_keyboard_set_layout(app->hid_keyboard, app->keyboard_layout_badge);
    }

    furi_string_free(path);
}
