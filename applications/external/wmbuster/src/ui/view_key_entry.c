/* Key entry scene: type the AES-128 key of the meter shown on the detail
 * screen (app->detail_manuf / detail_id) on the firmware's hex keypad.
 * Opened with OK on the Data page of a locked meter (ENC / BAD).
 *
 * Save puts the key in the in-memory store under app->lock, which the
 * worker holds while it looks keys up; the detail screen tries it on the
 * telegram kept with the meter when it is back. Then appends a line to keys.csv outside the lock (an SD
 * write must not stall the worker). A popup says how it went and closes
 * back to the detail screen after 2 s or on Back. Back on the keypad
 * leaves without saving. */

#include "../app/wmbus_app_i.h"
#include "../app/key_store.h"
#include "../protocol/wmbus_manuf.h"
#include <stdio.h>
#include <string.h>

enum {
    KeyEntryEventSave = 1,
    KeyEntryEventDone
};

static uint8_t s_key[16];
static char s_header[24];
static char s_text[64];

static void on_save(void* ctx) {
    WmbusApp* app = ctx;
    view_dispatcher_send_custom_event(app->view_dispatcher, KeyEntryEventSave);
}

static void on_popup_done(void* ctx) {
    WmbusApp* app = ctx;
    view_dispatcher_send_custom_event(app->view_dispatcher, KeyEntryEventDone);
}

void wmbus_view_key_entry_enter(void* ctx) {
    WmbusApp* app = ctx;
    if(!wmbus_heap_has(WMBUS_RARE_VIEW_HEAP)) {
        wmbus_no_memory_show(app);
        return;
    }
    wmbus_rare_view_open(app, WmbusViewByteInput);
    char m[4];
    wmbus_manuf_decode(app->detail_manuf, m);
    snprintf(s_header, sizeof(s_header), "Key %s %08lX", m, (unsigned long)app->detail_id);

    /* A meter whose key failed (BAD) opens on that key, so one mistyped
     * digit can be fixed instead of typing all 32 again. */
    memset(s_key, 0, sizeof(s_key));
    furi_mutex_acquire(app->lock, FuriWaitForever);
    if(app->key_store) key_store_lookup(app->key_store, app->detail_manuf, app->detail_id, s_key);
    furi_mutex_release(app->lock);

    byte_input_set_header_text(app->byte_input, s_header);
    byte_input_set_result_callback(app->byte_input, on_save, NULL, app, s_key, sizeof(s_key));
    view_dispatcher_switch_to_view(app->view_dispatcher, WmbusViewByteInput);
}

static void show_result(WmbusApp* app, const char* title, const char* text) {
    popup_reset(app->popup);
    popup_set_header(app->popup, title, 64, 12, AlignCenter, AlignCenter);
    popup_set_text(app->popup, text, 64, 38, AlignCenter, AlignCenter);
    popup_set_context(app->popup, app);
    popup_set_callback(app->popup, on_popup_done);
    popup_set_timeout(app->popup, 2000);
    popup_enable_timeout(app->popup);
    view_dispatcher_switch_to_view(app->view_dispatcher, WmbusViewPopup);
}

static void save(WmbusApp* app) {
    KeyStoreResult stored = KeyStoreNoMemory;
    bool written = false, auto_dec;
    furi_mutex_acquire(app->lock, FuriWaitForever);
    if(app->key_store)
        stored = key_store_set(app->key_store, app->detail_manuf, app->detail_id, s_key);
    auto_dec = app->settings.auto_decrypt;
    furi_mutex_release(app->lock);

    if(stored == KeyStoreNoMemory) {
        show_result(app, "Not enough memory", "Key not saved.\nClose USB apps");
        return;
    }
    if(stored == KeyStoreFull) {
        snprintf(
            s_text, sizeof(s_text), "Key list full (%d)\nRemove some in keys.csv", KEY_STORE_MAX);
        show_result(app, "Not saved", s_text);
        return;
    }
    const char* title = "Key saved";
    if(!wmbus_heap_has(WMBUS_OPEN_FILE_HEAP))
        title = "Not enough memory";
    else if(!key_store_append(app->key_store, app->detail_manuf, app->detail_id, s_key))
        title = "SD card error";
    else
        written = true;
    if(!written)
        snprintf(s_text, sizeof(s_text), "Used until exit,\nnot written to SD");
    else if(!auto_dec)
        snprintf(s_text, sizeof(s_text), "Auto-decrypt is off\nin Settings");
    else
        snprintf(s_text, sizeof(s_text), "Used from now on");
    show_result(app, title, s_text);
}

bool wmbus_view_key_entry_event(void* ctx, SceneManagerEvent e) {
    WmbusApp* app = ctx;
    if(wmbus_no_memory_event(app, e)) return true;
    if(e.type != SceneManagerEventTypeCustom) return false;
    if(e.event == KeyEntryEventSave) {
        save(app);
        memset(s_key, 0, sizeof(s_key));
        return true;
    }
    if(e.event == KeyEntryEventDone) {
        scene_manager_previous_scene(app->scene_manager);
        return true;
    }
    return false;
}

void wmbus_view_key_entry_exit(void* ctx) {
    WmbusApp* app = ctx;
    /* The keypad edits s_key in place (it keeps the pointer), so wiping
     * it also clears what the keypad would show next time. */
    memset(s_key, 0, sizeof(s_key));
    app->no_memory = false;
    popup_reset(app->popup);
}
