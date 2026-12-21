#include "../../g5_plugin_api.h"
#include "../../rgb_config.h"

#include <flipper_application/flipper_application.h>
#include <furi.h>
#include <furi_hal.h>
#include <dialogs/dialogs.h>
#include <gui/elements.h>
#include <gui/view.h>
#include <storage/storage.h>

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TAG "5GhostBLE"

typedef struct {
    int idx;
    char type;
    char addr[18];
    int rssi;
    unsigned mfg;
    char name[24];
    int seen;
    uint8_t raw[31];
    uint8_t raw_len;
} BLEDeviceDetails;

typedef struct {
    char label[24];
    char uuid[40];
} GattSvcHit;

#define BLEADV_SLOTS     16
#define BLEADV_HEX_MAX   62
#define BLEADV_LABEL_MAX 18
typedef struct {
    char hex[BLEADV_HEX_MAX + 1];
    char label[BLEADV_LABEL_MAX + 1];
} BleAdvSlot;

typedef struct G5BleCtx {
    const G5PluginHost* host;
    FuriMutex* data_mutex;

    View* ble_list_view;
    View* ble_info_view;
    View* gatt_view;
    View* ble_raw_view;

    BLEDeviceDetails* bleList;
    int bleCount;
    int last_ble_index;
    bool ble_scan_timed_out;
    bool ble_exported;
    bool ble_filter_alarms;
    bool ble_accumulate;
    bool ble_sweep_done;
    int selectedBle;
    volatile bool ble_scan_finish;
    volatile bool gatt_probe_finish;
    char near_label[16];

    uint8_t ibeacon_store[20];
    int ibeacon_secs;

    GattSvcHit gatt_svcs[8];
    int gatt_svc_count;
    char gatt_info_name[40];
    char gatt_info_mfg[40];
    char gatt_info_model[40];
    char gatt_info_fw[40];
    char gatt_err[16];
    int gatt_result_svc;
    bool gatt_timed_out;
    bool gatt_rx_open;

    volatile bool badble_ack;
    bool badble_ready;
    bool badble_load_failed;
    int badble_source;
    int badble_secs;
    char badble_name[G5_PLUGIN_BASENAME_MAX];
    bool badble_running;
    bool badble_done;
    int badble_inject_count;
    bool badble_last_fallback;
    int badble_conn;
    int badble_notify_ready;

    BleAdvSlot* bleadv_slots;
    int bleadv_slot_count;
    char bleadv_hex[64];
    char bleadv_label[20];
    int bleadv_secs;
    bool bleadv_waiting;
    bool bleadv_done;
    bool bleadv_unsupported;
    char bleadv_note[20];
    int bleadv_del;
} G5BleCtx;

typedef struct {
    G5BleCtx* app;
    int sel;
    int top;
    uint16_t ssid_px;
} BleListModel;

typedef struct {
    G5BleCtx* app;
    uint16_t ssid_px;
} BleInfoModel;

// Flow: menu -> ibeaconDurationScene (30/60/120s submenu) -> ibeaconInputScene (ByteInput
// 20B identity = UUID16 + major2 + minor2) -> ibeaconBroadcastScene (send BLEIBEACON, show
// identity). Self-contained timed command — the firmware releases the radio itself, so no
// STOP on exit (unlike beacon_info). Views are reused: submenu -> beaconListView,
// byteInput -> aPmacAddresView, widget -> beaconInfoView (no new views/modules).

static void ibeacon_duration_items_callback(void* context, uint32_t index) {
    G5BleCtx* app = context;
    const int secs[] = {30, 60, 120};
    app->ibeacon_secs = (index < 3) ? secs[index] : 30;
    app->host->ble_next_scene(app->host->app_ctx, G5_BLE_SCENE_IBEACON_INPUT);
}

static void ibeacon_duration_scene_on_enter(void* context) {
    G5BleCtx* app = context;
    submenu_reset(app->host->submenu);
    submenu_set_header(app->host->submenu, "Broadcast duration");
    submenu_add_item(app->host->submenu, "30 sec", 0, ibeacon_duration_items_callback, app);
    submenu_add_item(app->host->submenu, "60 sec", 1, ibeacon_duration_items_callback, app);
    submenu_add_item(app->host->submenu, "120 sec", 2, ibeacon_duration_items_callback, app);
    view_dispatcher_switch_to_view(
        app->host->view_dispatcher, app->host->shared_view_ids[G5_SHARED_VIEW_SUBMENU]);
}

static bool ibeacon_duration_scene_on_event(void* context, SceneManagerEvent event) {
    UNUSED(context);
    UNUSED(event);
    return false;
}

static void ibeacon_duration_scene_on_exit(void* context) {
    UNUSED(context);
}

// ByteInput commit: only post a custom event. Building + sending the UART command runs in
// on_event (dispatcher ctx), never inside this input callback — same ViewPort-lock safety
// as custom_beacon's text_input -> SsidAPInputSceneSaveEvent path.
static void ibeacon_byte_input_callback(void* context) {
    G5BleCtx* app = context;
    scene_manager_handle_custom_event(app->host->scene_manager, G5_EVT_IBEACON_SAVE);
}

static void ibeacon_input_scene_on_enter(void* context) {
    G5BleCtx* app = context;
    byte_input_set_header_text(app->host->byte_input, "UUID(16) Major(2) Minor(2)");
    byte_input_set_result_callback(
        app->host->byte_input, ibeacon_byte_input_callback, NULL, app, app->ibeacon_store, 20);
    view_dispatcher_switch_to_view(
        app->host->view_dispatcher, app->host->shared_view_ids[G5_SHARED_VIEW_BYTE_INPUT]);
}

static bool ibeacon_input_scene_on_event(void* context, SceneManagerEvent event) {
    G5BleCtx* app = context;
    if(event.type == SceneManagerEventTypeCustom && event.event == G5_EVT_IBEACON_SAVE) {
        app->host->ble_next_scene(app->host->app_ctx, G5_BLE_SCENE_IBEACON_BCAST);
        return true;
    }
    return false;
}

static void ibeacon_input_scene_on_exit(void* context) {
    G5BleCtx* app = context;
    if(app && app->host && app->host->byte_input) {
        byte_input_set_result_callback(app->host->byte_input, NULL, NULL, NULL, NULL, 0);
        byte_input_set_header_text(
            app->host->byte_input, app->host->empty_str ? app->host->empty_str : "");
    }
}

static void ibeacon_broadcast_scene_on_enter(void* context) {
    G5BleCtx* app = context;
    const uint8_t* b = app->ibeacon_store;
    uint16_t major = ((uint16_t)b[16] << 8) | b[17];
    uint16_t minor = ((uint16_t)b[18] << 8) | b[19];
    // BLEIBEACON <uuid32hex> <major> <minor> <secs>\n  (major/minor decimal, big-endian input)
    char cmd[80];
    int off = snprintf(cmd, sizeof(cmd), "BLEIBEACON ");
    for(int i = 0; i < 16; i++)
        off += snprintf(cmd + off, sizeof(cmd) - off, "%02X", b[i]);
    snprintf(cmd + off, sizeof(cmd) - off, " %u %u %d\n", major, minor, app->ibeacon_secs);
    app->host->uart_send(app->host->app_ctx, cmd, strlen(cmd));

    // Broadcast status page (reuses beacon-info widget/view). Firmware self-releases after
    // ibeacon_secs; Back returns to the menu (no STOP needed for a timed command).
    widget_reset(app->host->widget);
    widget_add_string_element(
        app->host->widget, 64, 8, AlignCenter, AlignTop, FontPrimary, "iBeacon TX");
    char line[32];
    snprintf(line, sizeof(line), "Major %u  Minor %u", major, minor);
    widget_add_string_element(
        app->host->widget, 64, 28, AlignCenter, AlignTop, FontSecondary, line);
    snprintf(line, sizeof(line), "Broadcasting %ds", app->ibeacon_secs);
    widget_add_string_element(
        app->host->widget, 64, 42, AlignCenter, AlignTop, FontSecondary, line);
    widget_add_string_element(
        app->host->widget, 64, 54, AlignCenter, AlignTop, FontSecondary, "Back to exit");
    view_dispatcher_switch_to_view(
        app->host->view_dispatcher, app->host->shared_view_ids[G5_SHARED_VIEW_WIDGET]);
    app->host->led_set_state(app->host->app_ctx, G5_FLED_BLE_IBEACON, 0u);
}

static bool ibeacon_broadcast_scene_on_event(void* context, SceneManagerEvent event) {
    G5BleCtx* app = context;
    if(event.type == SceneManagerEventTypeCustom && event.event == G5_EVT_IBEACON_DONE) {
        app->host->led_reset(app->host->app_ctx);
        return true;
    }
    return false;
}

static void ibeacon_broadcast_scene_on_exit(void* context) {
    G5BleCtx* app = context;
    app->host->led_reset(app->host->app_ctx);
    widget_reset(app->host->widget);
}

// ── 5Ghost ⑧b: BadBLE HID ────────────────────────────────────────────────────────────
// Flow: menu -> badbleConfigScene (VariableItemList: Payload / Duration / Start)
//   -> Payload OK: [preset] upload inline / [Custom SD] badbleFileScene (pick .txt + upload)
//   -> Start (ready-gated) -> badbleRunScene (send BADBLE <secs>, show CCCD-gated inject status).
// Payload bytes upload to the firmware buffer (BADBLEBEGIN/BADBLEDATA) exactly like the custom-portal
// PHTML* flow; the firmware types them once the host enables the keyboard-report CCCD (ble.cpp
// g5_ble_badble). Views reused: VariableItemList -> configAPView, widget -> beaconInfoView, browser
// -> DialogsApp (no new views/modules). "Repeatable" = Back to config then Start again = a fresh
// window (the firmware also re-injects on a CCCD disable->enable within one window).

#define BADBLE_MAX 512 // keystroke-payload cap; MUST match firmware G5_BADBLE_MAX (ble.h)

// Built-in payloads — HARMLESS by design (a demo line + a monospace 5Ghost banner). The point is to
// prove the injection path + user-controllable output, not to ship a script. Short enough that
// keySequence (~10ms/char) types them well inside the window. '\n' => Enter on the target.
typedef struct {
    const char* name;
    const char* text;
} BadblePreset;
static const BadblePreset badble_presets[] = {
    {"Demo text", "5Ghost BadBLE HID test "},
    {"Banner", "== 5Ghost WiFi Lab ==\nBadBLE HID demo\n"},
};
#define BADBLE_PRESET_COUNT ((int)(sizeof(badble_presets) / sizeof(badble_presets[0])))
#define BADBLE_SOURCE_CUSTOM \
    BADBLE_PRESET_COUNT // Payload index past the last preset = Custom (SD)

static const char* badble_secs_text(int s) {
    return (s == 120) ? "120s" : (s == 60) ? "60s" : "30s";
}
static const char* badble_source_name(int idx) {
    return (idx >= 0 && idx < BADBLE_PRESET_COUNT) ? badble_presets[idx].name : "Custom (SD)";
}

// Send one BADBLE* line and block until the firmware ACKs it (BADBLEOK, set on the UART worker).
// Mirrors ghost_phtml_send_wait; false on timeout so the caller aborts the upload.
static bool ghost_badble_send_wait(G5BleCtx* app, const char* line, size_t len) {
    app->badble_ack = false;
    app->host->uart_send(app->host->app_ctx, line, len);
    for(int t = 0; !app->badble_ack && t < 30; t++)
        furi_delay_ms(50);
    return app->badble_ack;
}

// Upload keystroke bytes to the firmware buffer in ACKed hex chunks (BADBLEBEGIN + BADBLEDATA), same
// pacing as the custom-portal upload: 40 bytes -> 80 hex + "BADBLEDATA " + '\n' = 92 B/line < the
// module's 128 B UART RX ring. Sets badble_ready/name on a fully-ACKed upload, fails closed otherwise
// (BADBLEBEGIN may already have cleared the module's previous payload). len clamped to BADBLE_MAX.
static bool ghost_badble_upload(G5BleCtx* app, const uint8_t* data, size_t len, const char* name) {
    if(len > BADBLE_MAX) len = BADBLE_MAX;
    static const char hexd[] = "0123456789abcdef";
    const size_t CHUNK = 40;
    char line[11 + CHUNK * 2 + 2]; // "BADBLEDATA " + hex + '\n'
    bool ok = ghost_badble_send_wait(app, "BADBLEBEGIN\n", 12); // clear the module buffer first
    for(size_t off = 0; ok && off < len; off += CHUNK) {
        size_t n = (len - off < CHUNK) ? (len - off) : CHUNK;
        memcpy(line, "BADBLEDATA ", 11);
        for(size_t i = 0; i < n; i++) {
            line[11 + i * 2] = hexd[data[off + i] >> 4];
            line[11 + i * 2 + 1] = hexd[data[off + i] & 0x0F];
        }
        line[11 + n * 2] = '\n';
        line[11 + n * 2 + 1] = '\0';
        ok = ghost_badble_send_wait(app, line, 11 + n * 2 + 1);
    }
    if(ok) {
        app->badble_ready = true;
        app->badble_load_failed = false;
        snprintf(app->badble_name, sizeof(app->badble_name), "%s", name);
    } else {
        app->badble_ready = false;
        app->badble_load_failed = true;
        app->badble_name[0] = '\0';
    }
    app->host->notify_saved(app->host->app_ctx, ok);
    return ok;
}

// Upload the selected built-in preset. Called from the dispatcher loop (never the input callback —
// the paced ACK wait would hold the ViewPort lock).
static void ghost_badble_upload_preset(G5BleCtx* app) {
    if(app->badble_source < 0 || app->badble_source >= BADBLE_PRESET_COUNT) return;
    const BadblePreset* p = &badble_presets[app->badble_source];
    view_dispatcher_switch_to_view(
        app->host->view_dispatcher, app->host->shared_view_ids[G5_SHARED_VIEW_LOADING]);
    ghost_badble_upload(app, (const uint8_t*)p->text, strlen(p->text), p->name);
}

// Pick a .txt keystroke file from SD and upload it. The blocking browser is called only from
// badbleFileScene on_enter (after the input callback + dispatcher event returned). Cancel keeps any
// earlier ready payload. Any read/upload failure fails closed. Mirrors ghost_load_custom_portal.
static void ghost_load_custom_payload(G5BleCtx* app) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    storage_simply_mkdir(storage, G5_PLUGIN_DATA_DIR "/badble");
    DialogsApp* dialogs = furi_record_open(RECORD_DIALOGS);
    FuriString* path = furi_string_alloc_set(G5_PLUGIN_DATA_DIR "/badble");
    DialogsFileBrowserOptions opts;
    dialog_file_browser_set_basic_options(&opts, ".txt", NULL);
    opts.base_path = G5_PLUGIN_DATA_DIR "/badble";
    bool picked = dialog_file_browser_show(dialogs, path, path, &opts);
    furi_record_close(RECORD_DIALOGS);
    if(!picked) {
        furi_string_free(path);
        furi_record_close(RECORD_STORAGE);
        return; // cancel: keep any earlier successful upload
    }
    char basename[G5_PLUGIN_BASENAME_MAX];
    app->host->copy_basename(basename, sizeof(basename), furi_string_get_cstr(path));
    uint8_t* buf = malloc(BADBLE_MAX); // 512 — fits the fw cap; temp heap (off stack & .bss)
    size_t buflen = 0;
    File* file = buf ? storage_file_alloc(storage) : NULL;
    bool read_ok = false;
    if(file &&
       storage_file_open(file, furi_string_get_cstr(path), FSAM_READ, FSOM_OPEN_EXISTING)) {
        uint64_t fsz = storage_file_size(file);
        size_t toread = (fsz > BADBLE_MAX) ? BADBLE_MAX :
                                             (size_t)fsz; // longer files truncate to cap
        if(toread > 0) {
            buflen = storage_file_read(file, buf, toread);
            read_ok = (buflen == toread);
        }
        storage_file_close(file);
    }
    if(file) storage_file_free(file);
    furi_string_free(path);
    furi_record_close(RECORD_STORAGE);
    if(!read_ok) {
        free(buf);
        app->badble_ready = false;
        app->badble_load_failed = true;
        app->badble_name[0] = '\0';
        app->host->notify_saved(app->host->app_ctx, false);
        return;
    }
    view_dispatcher_switch_to_view(
        app->host->view_dispatcher, app->host->shared_view_ids[G5_SHARED_VIEW_LOADING]);
    ghost_badble_upload(app, buf, buflen, basename);
    free(buf);
}

// ── config scene (VariableItemList: Payload / Duration / Start) ──
static void badble_payload_change_cb(VariableItem* item) {
    G5BleCtx* app = variable_item_get_context(item);
    int idx = variable_item_get_current_value_index(item);
    app->badble_source = idx;
    app->badble_ready = false; // source changed: must (re)load before Start
    app->badble_load_failed = false;
    variable_item_set_current_value_text(item, badble_source_name(idx));
}
static void badble_duration_change_cb(VariableItem* item) {
    G5BleCtx* app = variable_item_get_context(item);
    int idx = variable_item_get_current_value_index(item);
    const int secs[] = {30, 60, 120};
    app->badble_secs = secs[(idx >= 0 && idx < 3) ? idx : 0];
    variable_item_set_current_value_text(item, badble_secs_text(app->badble_secs));
}
static void badble_config_enter_cb(void* context, uint32_t index) {
    G5BleCtx* app = context;
    if(index == 0) {
        // Load: never open the browser / run paced UART in this input callback — defer to dispatcher.
        view_dispatcher_send_custom_event(
            app->host->view_dispatcher,
            (app->badble_source == BADBLE_SOURCE_CUSTOM) ? G5_EVT_BADBLE_LOAD_FILE :
                                                           G5_EVT_BADBLE_LOAD_PRESET);
    } else if(index == 2) {
        if(!app->badble_ready) {
            app->host->show_error_popup(
                app->host->app_ctx,
                "ERROR",
                app->badble_load_failed ? "Payload upload failed.\nOpen Payload, press OK." :
                                          "No payload loaded.\nOpen Payload, press OK.");
            return;
        }
        view_dispatcher_send_custom_event(app->host->view_dispatcher, G5_EVT_BADBLE_START);
    }
}
static void badble_config_build(G5BleCtx* app) {
    VariableItem* item;
    variable_item_list_reset(app->host->variable_list);
    item = variable_item_list_add(
        app->host->variable_list,
        "Payload",
        BADBLE_PRESET_COUNT + 1,
        badble_payload_change_cb,
        app);
    variable_item_set_current_value_index(item, app->badble_source);
    variable_item_set_current_value_text(item, badble_source_name(app->badble_source));
    item = variable_item_list_add(
        app->host->variable_list, "Duration", 3, badble_duration_change_cb, app);
    int di = (app->badble_secs == 120) ? 2 : (app->badble_secs == 60) ? 1 : 0;
    variable_item_set_current_value_index(item, di);
    variable_item_set_current_value_text(item, badble_secs_text(app->badble_secs));
    // "Go" (not "Start"): this only opens the run console; the actual inject is started there by
    // the user pressing OK. Naming it "Start" here made users expect an immediate send (it didn't).
    item = variable_item_list_add(app->host->variable_list, "Go", 1, NULL, app);
    variable_item_set_current_value_text(item, app->badble_ready ? app->badble_name : "load 1st");
    variable_item_list_set_enter_callback(app->host->variable_list, badble_config_enter_cb, app);
    view_dispatcher_switch_to_view(
        app->host->view_dispatcher, app->host->shared_view_ids[G5_SHARED_VIEW_VARLIST]);
}
static void badble_config_scene_on_enter(void* context) {
    G5BleCtx* app = context;
    app->host->set_menu_index_badble(app->host->app_ctx);
    badble_config_build(app);
}
static bool badble_config_scene_on_event(void* context, SceneManagerEvent event) {
    G5BleCtx* app = context;
    if(event.type == SceneManagerEventTypeCustom) {
        switch(event.event) {
        case G5_EVT_BADBLE_LOAD_FILE:
            app->host->ble_next_scene(app->host->app_ctx, G5_BLE_SCENE_BADBLE_FILE);
            return true;
        case G5_EVT_BADBLE_LOAD_PRESET:
            ghost_badble_upload_preset(app);
            badble_config_build(app); // refresh Start row (ready state) + return to configAPView
            return true;
        case G5_EVT_BADBLE_START:
            app->host->ble_next_scene(app->host->app_ctx, G5_BLE_SCENE_BADBLE_RUN);
            return true;
        default:
            break;
        }
    }
    return false;
}
static void badble_config_scene_on_exit(void* context) {
    G5BleCtx* app = context;
    variable_item_list_reset(app->host->variable_list);
}

// ── file scene (blocking SD .txt picker + upload, then back to config) ──
static void badble_file_scene_on_enter(void* context) {
    G5BleCtx* app = context;
    ghost_load_custom_payload(app);
    app->host->prev_scene(app->host->app_ctx); // back to config; its on_enter rebuilds -> ready
}
static bool badble_file_scene_on_event(void* context, SceneManagerEvent event) {
    UNUSED(context);
    UNUSED(event);
    return false;
}
static void badble_file_scene_on_exit(void* context) {
    UNUSED(context);
}

// ── run console — MANUAL send / stop / re-send (no auto-send; the user owns the timing) ──
// Reworked to the official Flipper BadUSB run range (OK = Start/Stop toggle) adapted to BadBLE's
// reality: the firmware runs the whole advertise -> pair -> CCCD -> settle -> inject window itself,
// so OK controls the SESSION (start / stop / re-send). The exact keystroke instant is still decided
// by the target's BLE pairing/CCCD subscribe — a HID physical constraint, identical to official
// BadUSB's BLE mode ("runs on connection"), not something the user can or should time. on_exit
// ALWAYS sends STOP so the fw window can never outlive this scene; that is what previously left the
// window blocking Serial1 and made a following payload re-upload time out (the reload bug).
static void badble_run_ok_cb(GuiButtonType result, InputType type, void* context) {
    G5BleCtx* app = context;
    if(result != GuiButtonTypeCenter || type != InputTypeShort) return;
    bool running = false;
    if(app->data_mutex && furi_mutex_acquire(app->data_mutex, FuriWaitForever) == FuriStatusOk) {
        running = app->badble_running;
        furi_mutex_release(app->data_mutex);
    }
    // Running -> Stop (abort the window); idle/done -> Start (begin a new inject session). Only post
    // an event here (dispatcher ctx sends the UART command), same ViewPort-lock safety as elsewhere.
    view_dispatcher_send_custom_event(
        app->host->view_dispatcher, running ? G5_EVT_BADBLE_STOP : G5_EVT_BADBLE_START);
}
static void badble_run_draw(G5BleCtx* app) {
    bool done = false;
    bool running = false;
    int inject_count = 0;
    bool last_fallback = false;
    int conn = 0;
    if(app->data_mutex && furi_mutex_acquire(app->data_mutex, FuriWaitForever) == FuriStatusOk) {
        done = app->badble_done;
        running = app->badble_running;
        inject_count = app->badble_inject_count;
        last_fallback = app->badble_last_fallback;
        conn = app->badble_conn;
        furi_mutex_release(app->data_mutex);
    }
    widget_reset(app->host->widget);
    widget_add_string_element(
        app->host->widget, 64, 2, AlignCenter, AlignTop, FontPrimary, "BadBLE HID");
    char l[48];
    snprintf(
        l,
        sizeof(l),
        "%s  %ds",
        app->badble_name[0] ? app->badble_name : "payload",
        app->badble_secs);
    widget_add_string_element(app->host->widget, 64, 18, AlignCenter, AlignTop, FontSecondary, l);
    const char* state = done             ? "Window done" :
                        !running         ? "Ready to start" :
                        inject_count > 0 ? "Injected!" :
                        conn             ? "Connected, pairing.." :
                                           "Advertising 5Ghost-HID";
    widget_add_string_element(
        app->host->widget, 64, 31, AlignCenter, AlignTop, FontSecondary, state);
    if(inject_count > 0) {
        snprintf(
            l, sizeof(l), "TX x%d %s", inject_count, last_fallback ? "(fallback)" : "(cccd-ready)");
        widget_add_string_element(
            app->host->widget, 64, 43, AlignCenter, AlignTop, FontSecondary, l);
    }
    // OK soft-key toggles the session (Start/Stop); Back exits (on_exit sends STOP). Label tracks state.
    widget_add_button_element(
        app->host->widget, GuiButtonTypeCenter, running ? "Stop" : "Start", badble_run_ok_cb, app);
}
static void badble_run_scene_on_enter(void* context) {
    G5BleCtx* app = context;
    // IDLE: do NOT auto-send. The inject window starts only when the user presses OK (Start).
    if(app->data_mutex && furi_mutex_acquire(app->data_mutex, FuriWaitForever) == FuriStatusOk) {
        app->badble_running = false;
        app->badble_done = false;
        app->badble_inject_count = 0;
        app->badble_last_fallback = false;
        app->badble_conn = 0;
        app->badble_notify_ready = 0;
        furi_mutex_release(app->data_mutex);
    }
    badble_run_draw(app);
    app->host->led_reset(app->host->app_ctx);
    view_dispatcher_switch_to_view(
        app->host->view_dispatcher, app->host->shared_view_ids[G5_SHARED_VIEW_WIDGET]);
}
static bool badble_run_scene_on_event(void* context, SceneManagerEvent event) {
    G5BleCtx* app = context;
    if(event.type != SceneManagerEventTypeCustom) return false;
    switch(event.event) {
    case G5_EVT_BADBLE_START: {
        // Start pressed: begin one inject session. Optimistically enter RUNNING so the soft-key
        // flips to Stop immediately; the fw's BADBLE:START/INJECT/OK lines refine the status.
        if(app->data_mutex &&
           furi_mutex_acquire(app->data_mutex, FuriWaitForever) == FuriStatusOk) {
            app->badble_running = true;
            app->badble_done = false;
            app->badble_inject_count = 0;
            app->badble_last_fallback = false;
            app->badble_conn = 0;
            app->badble_notify_ready = 0;
            furi_mutex_release(app->data_mutex);
        }
        char cmd[24];
        snprintf(cmd, sizeof(cmd), "BADBLE %d\n", app->badble_secs);
        app->host->uart_send(app->host->app_ctx, cmd, strlen(cmd));
        app->host->led_set_state(app->host->app_ctx, G5_FLED_BLE_BADBLE_WAIT, 0u);
        badble_run_draw(app);
        return true;
    }
    case G5_EVT_BADBLE_STOP:
        // Stop pressed: abort the fw window. The fw breaks its loop and emits BADBLE:OK, which the
        // UART worker turns into DONE (running->false, done->true) — the UI settles on "Window done".
        app->host->uart_send(app->host->app_ctx, "STOP\n", 5);
        app->host->led_reset(app->host->app_ctx);
        badble_run_draw(app);
        return true;
    case G5_EVT_BADBLE_UPDATE: {
        bool running = false;
        bool typing = false;
        if(app->data_mutex &&
           furi_mutex_acquire(app->data_mutex, FuriWaitForever) == FuriStatusOk) {
            running = app->badble_running;
            typing = (app->badble_inject_count > 0 || app->badble_notify_ready);
            furi_mutex_release(app->data_mutex);
        }
        if(running) {
            app->host->led_set_state(
                app->host->app_ctx,
                typing ? G5_FLED_BLE_BADBLE_TYPE : G5_FLED_BLE_BADBLE_WAIT,
                0u);
        }
        badble_run_draw(app); // worker already updated the state fields; just refresh in place
        return true;
    }
    case G5_EVT_BADBLE_DONE:
        app->host->led_reset(app->host->app_ctx);
        badble_run_draw(app); // worker already updated the state fields; just refresh in place
        return true;
    default:
        return false;
    }
}
static void badble_run_scene_on_exit(void* context) {
    G5BleCtx* app = context;
    // Always end the fw window on exit (Back). Without this the fw keeps blocking Serial1 for the
    // rest of the duration, so a payload re-upload from config would BADBLEBEGIN-timeout (reload bug).
    app->host->uart_send(app->host->app_ctx, "STOP\n", 5);
    if(app->data_mutex && furi_mutex_acquire(app->data_mutex, FuriWaitForever) == FuriStatusOk) {
        app->badble_running = false;
        furi_mutex_release(app->data_mutex);
    }
    app->host->led_reset(app->host->app_ctx);
    widget_reset(app->host->widget);
}

// 5Ghost P6: map a Bluetooth SIG company identifier (the manufacturer-data prefix
// carried in the advert) to a short vendor name for the list/detail views. IDs are
// from the official Bluetooth SIG Assigned Numbers registry (Nordic bluetooth-
// numbers-database mirror). Returns NULL for unknown IDs or mfg==0 (no mfg data).
static const char* ble_vendor_name(unsigned mfg) {
    switch(mfg) {
    case 0x004C:
        return "Apple";
    case 0x0006:
        return "Microsoft";
    case 0x00E0:
        return "Google";
    case 0x0075:
        return "Samsung";
    case 0x038F:
        return "Xiaomi";
    case 0x027D:
        return "Huawei";
    case 0x012D:
        return "Sony";
    case 0x009E:
        return "Bose";
    case 0x0087:
        return "Garmin";
    case 0x067C:
        return "Tile";
    case 0x01DA:
        return "Logitech";
    case 0x0171:
        return "Amazon";
    case 0x0059:
        return "Nordic";
    case 0x005D:
        return "Realtek";
    case 0x02E5:
        return "Espressif";
    case 0x0553:
        return "Nintendo";
    case 0x049C:
        return "Sennheiser";
    case 0x075A:
        return "Harman";
    default:
        return NULL;
    }
}

// WiFi vendor lookup is g5_oui_lookup(), loaded once from the SD table.
// BLE company ids above are a different namespace.

static void ghost_export_ble_csv(G5BleCtx* app) {
    if(app->bleCount <= 0) return;
    Storage* storage = furi_record_open(RECORD_STORAGE);
    app->host->ensure_data_dir(storage);
    DateTime dt;
    furi_hal_rtc_get_datetime(&dt);
    char path[128];
    snprintf(
        path,
        sizeof(path),
        G5_PLUGIN_DATA_DIR "/ble/ble_%04d%02d%02d_%02d%02d%02d.csv",
        dt.year,
        dt.month,
        dt.day,
        dt.hour,
        dt.minute,
        dt.second);
    File* file = storage_file_alloc(storage);
    bool ok = false;
    if(storage_file_open(file, path, FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
        const char* hdr = "idx,type,addr,rssi,mfg,vendor,name\n";
        storage_file_write(file, hdr, strlen(hdr));
        char name_esc[48];
        char row[128];
        for(int i = 0; i < app->bleCount; i++) {
            app->host->csv_escape(app->bleList[i].name, name_esc, sizeof(name_esc));
            const char* vend = ble_vendor_name(app->bleList[i].mfg);
            int n = snprintf(
                row,
                sizeof(row),
                "%d,%c,%s,%d,%04X,%s,%s\n",
                app->bleList[i].idx,
                app->bleList[i].type,
                app->bleList[i].addr,
                app->bleList[i].rssi,
                app->bleList[i].mfg,
                vend ? vend : "",
                name_esc);
            if(n > 0) storage_file_write(file, row, (size_t)n);
        }
        app->ble_exported = true;
        ok = true;
        FURI_LOG_I(TAG, "5Ghost: BLE scan exported -> %s", path);
    } else {
        FURI_LOG_E(TAG, "5Ghost: BLE export failed: %s", storage_file_get_error_desc(file));
    }
    storage_file_close(file);
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
    app->host->notify_saved(app->host->app_ctx, ok);
}

// BLE list rows: one-char type badge (F=Flipper, A=Find My tracker, blank=plain),
// name (or address when unnamed), RSSI. Header carries the Flipper/tracker tally.
// 5Ghost: BLE list ordering — defensive-first. Trackers ('A') then Flippers
// ('F') sort to the top (the signals a user actually cares about), plain
// devices after; within a class, stronger RSSI first. Applied once when the
// list scene opens (single-threaded, scan already finished — no race).
static int ble_type_rank(char t) {
    return (t == 'A') ? 0 : (t == 'F') ? 1 : 2;
}
// Insertion sort (Flipper's API disables qsort). bleCount is small (tens) so
// O(n^2) is fine. Stable: equal rank + equal RSSI keeps discovery order.
static void ble_sort_list(BLEDeviceDetails* a, int n) {
    for(int i = 1; i < n; i++) {
        BLEDeviceDetails key = a[i];
        int kr = ble_type_rank(key.type);
        int j = i - 1;
        while(j >= 0) {
            int jr = ble_type_rank(a[j].type);
            bool after = (jr > kr) || (jr == kr && a[j].rssi < key.rssi);
            if(!after) break;
            a[j + 1] = a[j];
            j--;
        }
        a[j + 1] = key;
    }
}

// 阶段1: "alarms only" filter. Because ble_sort_list orders trackers ('A') then
// Flippers ('F') ahead of every plain device, the alarm devices form a contiguous
// prefix of the sorted list — so filtering is just capping the effective length to
// the alarm count, with no index remap (the list stays sorted from the scene's
// on_enter). Requires the list to be sorted; only ever read after ble_list_scene_on_enter.
static int ble_alarm_count(G5BleCtx* app) {
    int n = 0;
    for(int i = 0; i < app->bleCount; i++)
        if(app->bleList[i].type == 'F' || app->bleList[i].type == 'A') n++;
    return n;
}
static int ble_eff_count(G5BleCtx* app) {
    return app->ble_filter_alarms ? ble_alarm_count(app) : app->bleCount;
}

// 5Ghost anti-stalk: 把"存在追踪器"细化为"是否疑似跟踪你"。参考 AirGuard
// (TU Darmstadt SEEMOO): 一个 tracker 只有近距离 + 跨多轮 BLESCAN 持续出现,
// 才是 stalking 信号,而非路过的别人的 AirTag。RSSI + seen 都来自现有累积逻辑,
// 零新结构体字段。0 = 非跟踪信号;1 = 近距离追踪器(单轮,仅提示);
// 2 = 疑似跟踪(近距离 + 持续,触发震动告警)。
#define BLE_STALK_NEAR_RSSI  (-70) // 近距离阈值(约数米内)
#define BLE_STALK_MIN_ROUNDS 3 // 跨多少轮 BLESCAN 持续出现算"跟随"
static int ble_stalk_level(const BLEDeviceDetails* d) {
    if(d->type != 'A') return 0;
    if(d->rssi < BLE_STALK_NEAR_RSSI) return 0;
    return (d->seen >= BLE_STALK_MIN_ROUNDS) ? 2 : 1;
}
// Count devices at stalk level 2 (near + persistent). Drives the vibro alarm and
// the "!STALK n" header chip. Read only after ble_list_scene_on_enter (sorted).
static int ble_stalk_count(G5BleCtx* app) {
    int n = 0;
    for(int i = 0; i < app->bleCount; i++)
        if(ble_stalk_level(&app->bleList[i]) >= 2) n++;
    return n;
}

static void ble_list_draw_locked(Canvas* canvas, BleListModel* m, G5BleCtx* app) {
    if(app->bleCount <= 0) {
        const char* main_s = "No BLE devices";
        const char* sub_s = "Right: scan";
        if(app->host->uart_port_busy(app->host->app_ctx)) {
            main_s = "USART busy";
            sub_s = "Listen UART=None";
        } else if(app && app->ble_scan_timed_out) {
            main_s = "No response";
            sub_s = "Right: scan";
        }
        app->host->ui_header(canvas, "BLE", NULL);
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str_aligned(canvas, 64, 32, AlignCenter, AlignCenter, main_s);
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str_aligned(canvas, 64, 46, AlignCenter, AlignCenter, sub_s);
        return;
    }

    int nf = 0, na = 0;
    for(int i = 0; i < app->bleCount; i++) {
        if(app->bleList[i].type == 'F')
            nf++;
        else if(app->bleList[i].type == 'A')
            na++;
    }
    int eff = ble_eff_count(app); // 阶段1: rows shown = all, or alarms-only prefix

    // 阶段1: filter is on but this scan has no Flipper/tracker — guide back to the
    // full list instead of a blank screen (Left toggles the filter).
    if(app->ble_filter_alarms && eff <= 0) {
        app->host->ui_header(canvas, "Alerts 0", NULL);
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str_aligned(canvas, 64, 32, AlignCenter, AlignCenter, "No alarms");
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str_aligned(canvas, 64, 46, AlignCenter, AlignCenter, "Left: show all");
        return;
    }

    // Header: left title = current view ("BLE n" all / "Alerts n" filtered). F/A stay
    // hidden while zero (they are 0 ~90% of the time = noise); the moment a Flipper or a
    // Find My tracker is seen, the right ">scan" hint is replaced by an inverted alert
    // chip so a detection reads as an alarm, not a tally. Tracker takes priority — it is
    // the defensive anti-stalk signal. When filtered, the title already carries the
    // alarm count, so the right slot hints that Left returns to the full list.
    char title[20]; // "Alerts " + int; wider than "BLE %d" to satisfy -Wformat-truncation
    if(app->ble_filter_alarms) {
        snprintf(title, sizeof(title), "Alerts %d", eff);
        app->host->ui_header(canvas, title, "Left=all");
    } else {
        snprintf(title, sizeof(title), "BLE %d", app->bleCount);
        if(nf > 0 || na > 0) {
            char chip[28]; // headroom so -Wformat-truncation is satisfied (nf/na are <= 48)
            int ns = ble_stalk_count(app); // anti-stalk: near + persistent trackers
            if(ns > 0)
                snprintf(chip, sizeof(chip), "!STALK %d", ns);
            else if(nf > 0 && na > 0)
                snprintf(chip, sizeof(chip), "!F%d T%d", nf, na);
            else if(na > 0)
                snprintf(chip, sizeof(chip), "!Track %d", na);
            else
                snprintf(chip, sizeof(chip), "!Flip %d", nf);
            app->host->ui_header(canvas, title, NULL);
            canvas_set_font(canvas, FontSecondary);
            int w = canvas_string_width(canvas, chip);
            canvas_draw_box(canvas, 124 - w - 2, 1, w + 3, 11);
            canvas_set_color(canvas, ColorWhite);
            canvas_draw_str(canvas, 124 - w, 9, chip);
            canvas_set_color(canvas, ColorBlack);
        } else {
            app->host->ui_header(canvas, title, ">scan");
        }
    }

    for(int row = 0; row < G5_PLUGIN_LIST_ROWS; row++) {
        int i = m->top + row;
        if(i >= eff) break;
        BLEDeviceDetails* d = &app->bleList[i];
        int y = G5_PLUGIN_LIST_TOP + row * G5_PLUGIN_LIST_RH;
        int yb = y + G5_PLUGIN_LIST_RH - 3;
        bool sel = (i == m->sel);
        if(sel) {
            canvas_set_color(canvas, ColorBlack);
            canvas_draw_box(canvas, 0, y, 121, G5_PLUGIN_LIST_RH);
            canvas_set_color(canvas, ColorWhite);
        } else {
            canvas_set_color(canvas, ColorBlack);
        }
        canvas_set_font(canvas, FontSecondary);

        int sl = ble_stalk_level(d);
        const char* badge = (d->type == 'F') ? "F" :
                            (sl >= 2)        ? "!" : // anti-stalk: near + persistent tracker
                            (d->type == 'A') ? "A" :
                                               "";
        int textx = 4;
        if(badge[0]) {
            canvas_draw_str(canvas, 4, yb, badge);
            textx = 13;
        }

        char rs[12];
        if(d->rssi < 0)
            snprintf(rs, sizeof(rs), "%d", d->rssi);
        else
            strcpy(rs, "--");
        int rw = canvas_string_width(canvas, rs);
        canvas_draw_str(canvas, 116 - rw, yb, rs);

        char label[40];
        label[0] = '\0';
        if(d->name[0] && strcmp(d->name, "-") != 0)
            app->host->ui_ssid(d->name, label, sizeof(label));
        if(!label[0]) {
            // no advertised name: fall back to "~Vendor" from the mfg company id so a
            // plain device reads as e.g. ~Apple instead of a raw MAC; MAC if unknown.
            const char* v = ble_vendor_name(d->mfg);
            if(v) {
                label[0] = '~';
                strncpy(label + 1, v, sizeof(label) - 2);
                label[sizeof(label) - 1] = '\0';
            }
        }
        if(!label[0]) {
            strncpy(label, d->addr, sizeof(label) - 1);
            label[sizeof(label) - 1] = '\0';
        }
        int labelw = 112 - rw - textx;
        while(label[0] && canvas_string_width(canvas, label) > labelw)
            label[strlen(label) - 1] = '\0';
        canvas_draw_str(canvas, textx, yb, label);
    }

    canvas_set_color(canvas, ColorBlack);
    if(eff > G5_PLUGIN_LIST_ROWS)
        elements_scrollbar_pos(
            canvas, 125, G5_PLUGIN_LIST_TOP, 64 - G5_PLUGIN_LIST_TOP, m->sel, eff);
}

static void ble_list_draw_callback(Canvas* canvas, void* model) {
    BleListModel* m = model;
    G5BleCtx* app = m->app;
    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);
    if(!app || !app->host) return;
    bool locked = app->data_mutex &&
                  furi_mutex_acquire(app->data_mutex, FuriWaitForever) == FuriStatusOk;
    ble_list_draw_locked(canvas, m, app);
    if(locked) furi_mutex_release(app->data_mutex);
}

static bool ble_list_input_callback(InputEvent* event, void* context) {
    G5BleCtx* app = context;
    if(event->type != InputTypeShort && event->type != InputTypeRepeat) return false;

    // Right always merge-rescans, including an empty list. OK never starts a scan.
    if(event->key == InputKeyRight) {
        app->ble_accumulate =
            true; // 5Ghost FUNC-C: re-scan merges into the accumulated list (dedup by MAC)
        app->host->ble_next_scene(app->host->app_ctx, G5_BLE_SCENE_SCAN);
        return true;
    }
    if(app->bleCount <= 0) return false;

    // OK opens the per-device detail page. Left has no action on this list.
    if(event->key == InputKeyOk) {
        if(ble_eff_count(app) <= 0) return true;
        with_view_model(
            app->ble_list_view, BleListModel * m, { app->selectedBle = m->sel; }, false);
        app->host->ble_next_scene(app->host->app_ctx, G5_BLE_SCENE_INFO);
        return true;
    }

    int eff = ble_eff_count(app);
    bool handled = false;
    with_view_model(
        app->ble_list_view,
        BleListModel * m,
        {
            if(event->key == InputKeyUp) {
                if(m->sel > 0) m->sel--;
                if(m->sel < m->top) m->top = m->sel;
                handled = true;
            } else if(event->key == InputKeyDown) {
                if(m->sel < eff - 1) m->sel++;
                if(m->sel >= m->top + G5_PLUGIN_LIST_ROWS)
                    m->top = m->sel - G5_PLUGIN_LIST_ROWS + 1;
                handled = true;
            }
        },
        true);
    return handled;
}

// BLE hub. Scan nearby is the only fresh (clearing) sweep. Nearby n reopens the
// last result without scanning. Saved never touches the radio.
static void ble_menu_cb(void* context, uint32_t index) {
    G5BleCtx* app = context;
    const bool have = app->ble_sweep_done;
    const uint32_t saved_i = have ? 2u : 1u;
    if(index == 0) {
        app->ble_accumulate = false;
        app->host->ble_next_scene(app->host->app_ctx, G5_BLE_SCENE_SCAN);
        return;
    }
    if(have && index == 1) {
        app->host->ble_next_scene(app->host->app_ctx, G5_BLE_SCENE_LIST);
        return;
    }
    if(index == saved_i) app->host->ble_next_scene(app->host->app_ctx, G5_BLE_SCENE_ADV_LIB);
}

static void ble_menu_scene_on_enter(void* context) {
    G5BleCtx* app = context;
    submenu_reset(app->host->submenu);
    submenu_set_header(app->host->submenu, "BLE");
    submenu_add_item(app->host->submenu, "Scan nearby", 0, ble_menu_cb, app);
    uint32_t next = 1;
    if(app->ble_sweep_done) {
        // Submenu may keep the pointer. GUI thread only, so a static buffer is enough.
        snprintf(app->near_label, sizeof(app->near_label), "Nearby %d", app->bleCount);
        submenu_add_item(app->host->submenu, app->near_label, next, ble_menu_cb, app);
        next++;
    }
    submenu_add_item(app->host->submenu, "Saved", next, ble_menu_cb, app);
    view_dispatcher_switch_to_view(
        app->host->view_dispatcher, app->host->shared_view_ids[G5_SHARED_VIEW_SUBMENU]);
}
static bool ble_menu_scene_on_event(void* context, SceneManagerEvent event) {
    UNUSED(context);
    UNUSED(event);
    return false;
}
static void ble_menu_scene_on_exit(void* context) {
    UNUSED(context);
}

static void ble_data_barrier(G5BleCtx* app) {
    if(app && app->data_mutex &&
       furi_mutex_acquire(app->data_mutex, FuriWaitForever) == FuriStatusOk) {
        furi_mutex_release(app->data_mutex);
    }
}

static void ble_scan_finish(G5BleCtx* app, bool timed_out) {
    app->host->scan_timer_stop(app->host->app_ctx);
    app->host->ble_rx_set_open(app->host->app_ctx, false);
    /* Wait for any in-flight UART worker BLE:/BLERAW: write under data_mutex to complete. */
    ble_data_barrier(app);
    app->ble_scan_timed_out = timed_out;
    app->ble_sweep_done = true;
    app->host->ble_next_scene(app->host->app_ctx, G5_BLE_SCENE_LIST);
}

// bleScanScene: send BLESCAN, show live non-blocking progress view until BLE:OK (or timeout),
// then go to the results list. Back sends STOP and exits in <100ms.
static void ble_scan_scene_on_enter(void* context) {
    G5BleCtx* app = context;

    // 5Ghost: a new/refreshed sweep starts selection at the top. Only a Back from the detail
    // card keeps the prior row, and that path does NOT pass through this scene — so resetting
    // here lets ble_list_scene_on_enter restore selectedBle unconditionally (fresh -> row 0).
    app->selectedBle = 0;
    app->host->ble_rx_set_open(app->host->app_ctx, false);

    // 5Ghost FUNC-C: a fresh session (menu entry) clears; accumulate mode (Right re-scan)
    // keeps the list so this sweep merges (dedup by MAC) into what's already there.
    int live_count = 0;
    if(app->data_mutex && furi_mutex_acquire(app->data_mutex, FuriWaitForever) == FuriStatusOk) {
        if(!app->ble_accumulate) {
            free(app->bleList); // fixed-width rows: no per-item free (names aren't strdup'd)
            app->bleList = NULL;
            app->bleCount = 0;
        }
        app->last_ble_index = -1;
        live_count = app->bleCount;
        furi_mutex_release(app->data_mutex);
    }
    app->host->ble_set_live_count(app->host->app_ctx, live_count);
    app->ble_exported = false;

    if(app->host->uart_port_busy(app->host->app_ctx)) {
        app->ble_scan_timed_out = true;
        app->host->ble_next_scene(app->host->app_ctx, G5_BLE_SCENE_LIST);
        return;
    }

    // BLESCAN runs a ~8s passive scan, streaming BLE: rows then BLE:OK.
    // Wait ~12s (48 x 250ms), extended by +9s per queued cancelled scan (cap 40s).
    app->ble_scan_finish = false;
    app->ble_scan_timed_out = false;
    app->host->ble_rx_set_open(app->host->app_ctx, true);
    int ble_ticks = 48 + (int)app->host->ble_rx_skip_count(app->host->app_ctx) * 36;
    if(ble_ticks > 160) ble_ticks = 160;
    app->host->scan_timer_start(app->host->app_ctx, ble_ticks, G5_FLED_SCAN_BLE);
    app->host->uart_send(app->host->app_ctx, "BLESCAN\n", 8);
}

static bool ble_scan_scene_on_event(void* context, SceneManagerEvent event) {
    G5BleCtx* app = context;
    if(event.type == SceneManagerEventTypeBack) {
        app->host->scan_timer_stop(app->host->app_ctx);
        app->host->ble_rx_set_open(app->host->app_ctx, false);
        ble_data_barrier(app);
        if(!app->host->uart_port_busy(app->host->app_ctx)) {
            app->host->uart_send(app->host->app_ctx, "STOP\n", 5);
        }
        if(app->host->ble_search_prev_scene(app->host->app_ctx, G5_BLE_SCENE_MENU)) {
            return true;
        }
        return false;
    }
    if(event.type == SceneManagerEventTypeCustom) {
        if(!app->host->scan_is_ble_mode(app->host->app_ctx)) return false;
        if(event.event == G5_EVT_SCAN_DONE) {
            if(app->host->scan_done_matches_gen(app->host->app_ctx)) ble_scan_finish(app, false);
            return true;
        }
        if(event.event == G5_EVT_SCAN_TICK) {
            if(app->ble_scan_finish) {
                ble_scan_finish(app, false);
                return true;
            }
            int elapsed = 0;
            int wait_left = 0;
            bool timed_out =
                app->host->scan_tick_advance(app->host->app_ctx, &elapsed, &wait_left);
            (void)wait_left;
            if((elapsed & 1) == 0) {
                app->host->led_pulse_state(app->host->app_ctx, G5_FLED_SCAN_BLE);
            }
            if(timed_out) {
                ble_scan_finish(app, true);
            }
            return true;
        }
    }
    return false;
}

static void ble_scan_scene_on_exit(void* context) {
    G5BleCtx* app = context;
    if(app->host->scan_is_ble_mode(app->host->app_ctx)) {
        app->host->scan_timer_stop(app->host->app_ctx);
        app->host->ble_rx_set_open(app->host->app_ctx, false);
        ble_data_barrier(app);
        if(!app->host->uart_port_busy(app->host->app_ctx)) {
            app->host->uart_send(app->host->app_ctx, "STOP\n", 5);
        }
    } else {
        app->host->led_reset(app->host->app_ctx);
    }
}

static void ble_list_scene_on_enter(void* context) {
    G5BleCtx* app = context;
    if(app->bleCount > 0 && !app->ble_exported) {
        ghost_export_ble_csv(app);
    }
    // Order the list defensive-first (trackers/Flippers on top, then by RSSI) so
    // the alarm-worthy devices don't scroll off the bottom. Done here, after the
    // scan finished and before the view binds, so sel/top start at a sorted 0.
    if(app->bleCount > 1) {
        ble_sort_list(app->bleList, app->bleCount);
    }
    // 5Ghost anti-stalk: 疑似跟踪(近距离 + 持续)时震动告警一次,让用户不必盯屏幕。
    if(ble_stalk_count(app) > 0) {
        app->host->notify_single_vibro(app->host->app_ctx);
    }
    bool ble_has_tracker = false;
    bool ble_has_flipper = false;
    for(int i = 0; i < app->bleCount; i++) {
        if(app->bleList[i].type == 'A') {
            ble_has_tracker = true;
        } else if(app->bleList[i].type == 'F') {
            ble_has_flipper = true;
        }
    }
    if(ble_has_tracker) {
        app->host->led_event(app->host->app_ctx, G5_FLED_EVT_BLE_TRACKER);
    } else if(ble_has_flipper) {
        app->host->led_event(app->host->app_ctx, G5_FLED_EVT_BLE_FLIPPER);
    }
    with_view_model(
        app->ble_list_view,
        BleListModel * m,
        {
            m->app = app;
            // Restore the selection so Back from the detail card returns to the same row (not
            // row 0). A fresh/refreshed scan reset selectedBle to 0 in ble_scan_scene_on_enter,
            // so that path still lands on the top. Clamp top to keep sel visible (like wifiList).
            m->sel =
                (app->selectedBle >= 0 && app->selectedBle < app->bleCount) ? app->selectedBle : 0;
            if(m->sel < m->top) m->top = m->sel;
            if(m->sel >= m->top + G5_PLUGIN_LIST_ROWS) m->top = m->sel - G5_PLUGIN_LIST_ROWS + 1;
            if(m->top < 0) m->top = 0;
        },
        true);
    view_dispatcher_switch_to_view(
        app->host->view_dispatcher, app->host->ble_view_ids[G5_BLE_VIEW_LIST]);
}
static bool ble_list_scene_on_event(void* context, SceneManagerEvent event) {
    G5BleCtx* app = context;
    if(event.type == SceneManagerEventTypeBack) {
        // Skip the loading scan scene. Land on the BLE menu, not the home screen.
        app->host->ble_search_prev_scene(app->host->app_ctx, G5_BLE_SCENE_MENU);
        return true;
    }
    return false;
}
static void ble_list_scene_on_exit(void* context) {
    G5BleCtx* app = context;
    app->host->led_reset(app->host->app_ctx);
}

// 5Ghost P6: single BLE device detail card. Kind spelled out (from the firmware
// type byte), MAC, RSSI, and vendor (company-id lookup + raw hex). Own Canvas View;
// reads the selected device live via app->selectedBle. Back returns to the list.
// 5Ghost ③④: one hex nibble, or -1 if not a hex digit (no ctype dependency).
static int hex_nib(char c) {
    if(c >= '0' && c <= '9') return c - '0';
    if(c >= 'A' && c <= 'F') return c - 'A' + 10;
    if(c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}

// 5Ghost ④: Google Find My Device (FMDN) verdict over raw advert bytes — service data
// (AD type 0x16) with 16-bit UUID 0xFEAA whose frame byte is 0x41. Mirrors the firmware
// g5_is_fmdn (ble.cpp); 0xFEAA + non-0x41 (Eddystone) is NOT FMDN. Bounds match the
// firmware walk (length>1, AD structure fits in 31B).
static bool fap_is_fmdn(const uint8_t* raw, uint8_t len) {
    uint8_t pos = 0;
    while(pos < len) {
        uint8_t length = raw[pos++];
        if(length > 0x01 && (pos + length) <= 31) {
            if(raw[pos] == 0x16 && (length - 1) >= 3) {
                uint16_t uuid = (uint16_t)raw[pos + 1] | ((uint16_t)raw[pos + 2] << 8);
                if(uuid == 0xFEAA && raw[pos + 3] == 0x41) return true;
            }
        }
        pos += length;
    }
    return false;
}

static void ble_info_draw_locked(Canvas* canvas, G5BleCtx* app) {
    if(!app->bleList || app->selectedBle < 0 || app->selectedBle >= app->bleCount) {
        app->host->ui_header(canvas, "BLE INFO", NULL);
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str_aligned(canvas, 64, 38, AlignCenter, AlignCenter, "No device");
        return;
    }
    BLEDeviceDetails* d = &app->bleList[app->selectedBle];
    const char* vendor = ble_vendor_name(d->mfg);

    // header: advertised name if any, else the vendor, else a generic label
    char title[34];
    title[0] = '\0';
    if(d->name[0] && strcmp(d->name, "-") != 0) app->host->ui_ssid(d->name, title, sizeof(title));
    if(!title[0] && vendor) {
        strncpy(title, vendor, sizeof(title) - 1);
        title[sizeof(title) - 1] = '\0';
    }
    if(!title[0]) strcpy(title, "BLE Device");
    canvas_set_font(canvas, FontPrimary);
    while(title[0] && canvas_string_width(canvas, title) > 122)
        title[strlen(title) - 1] = '\0';
    app->host->ui_header(canvas, title, NULL);

    canvas_set_font(canvas, FontSecondary);
    // line 1: device kind (firmware type byte) on the left, RSSI right-aligned
    const char* kind = (d->type == 'F') ? "Flipper Zero" : (d->type == 'A') ? "Tracker" : "Device";
    canvas_draw_str(canvas, 4, 24, kind);
    char rs[20];
    snprintf(rs, sizeof(rs), "%d RSSI", d->rssi);
    int rw = canvas_string_width(canvas, rs);
    canvas_draw_str(canvas, 126 - rw, 24, rs);

    // line 2: MAC (left) + round count (right, accumulate mode only — persistent presence)
    canvas_draw_str(canvas, 4, 37, d->addr);
    if(d->seen > 1) {
        char sn[12];
        snprintf(sn, sizeof(sn), "x%d", d->seen);
        int sw = canvas_string_width(canvas, sn);
        canvas_draw_str(canvas, 126 - sw, 37, sn);
    }

    // line 3: vendor name + raw company id. A Google FMDN tracker advertises via service
    // data (0xFEAA frame 0x41) and carries no manufacturer company id, so it would fall to
    // "No vendor data" — label it explicitly (④: the fourth tracker family, from raw bytes).
    char vend[32];
    if(d->type == 'A' && fap_is_fmdn(d->raw, d->raw_len))
        strcpy(vend, "Google FMDN");
    else if(vendor)
        snprintf(vend, sizeof(vend), "%s (%04X)", vendor, d->mfg);
    else if(d->mfg)
        snprintf(vend, sizeof(vend), "Vendor ID %04X", d->mfg);
    else
        strcpy(vend, "No vendor data");
    canvas_draw_str(canvas, 4, 49, vend);

    // line 4: anti-stalk verdict. Only trackers ('A') reach level >= 1 (ble_stalk_level
    // gates on type). Level 2 = near + seen across rounds -> inverted alarm bar.
    int sl = ble_stalk_level(d);
    if(sl >= 2) {
        canvas_draw_box(canvas, 0, 52, 128, 12);
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_str(canvas, 4, 61, "! Possible tracking");
        canvas_set_color(canvas, ColorBlack);
    } else if(sl == 1) {
        canvas_draw_str(canvas, 4, 61, "Nearby tracker - rescan");
    } else {
        // 5Ghost ②③: line4 hint for a non-alarm device — GATT active recon (OK, caps 'C')
        // and/or the raw-advert view (Right, available once a BLERAW line was parsed).
        const bool gatt = app->host->fw_has_cap(app->host->app_ctx, 'C');
        const bool raw = d->raw_len > 0;
        if(gatt && raw)
            canvas_draw_str(canvas, 4, 61, "OK:GATT >:Raw ^:Rdr");
        else if(gatt)
            canvas_draw_str(canvas, 4, 61, "OK:GATT  ^:Radar");
        else if(raw)
            canvas_draw_str(canvas, 4, 61, ">:Raw  ^:Radar");
        else
            canvas_draw_str(canvas, 4, 61, "Up/Left: Signal Radar");
    }
}

static void ble_info_draw_callback(Canvas* canvas, void* model) {
    BleInfoModel* m = model;
    G5BleCtx* app = m->app;
    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);
    if(!app || !app->host) return;
    bool locked = app->data_mutex &&
                  furi_mutex_acquire(app->data_mutex, FuriWaitForever) == FuriStatusOk;
    ble_info_draw_locked(canvas, app);
    if(locked) furi_mutex_release(app->data_mutex);
}

static bool ble_info_input_callback(InputEvent* event, void* context) {
    G5BleCtx* app = context;
    if(!app || !app->host) return false;
    bool has_dev = false;
    if(app->data_mutex && furi_mutex_acquire(app->data_mutex, FuriWaitForever) == FuriStatusOk) {
        has_dev =
            (app->bleList != NULL && app->selectedBle >= 0 && app->selectedBle < app->bleCount);
        furi_mutex_release(app->data_mutex);
    }
    if(!has_dev) return false;
    // 5Ghost ②: OK starts a GATT active-recon probe of the selected device (caps 'C').
    // 5Ghost ③: Right opens the raw-advert view. V3-05: Up/Left opens RF Signal Radar.
    // Only POST custom events here — scene on_event does next_scene (ViewPort lock).
    if(event->type == InputTypeShort && event->key == InputKeyOk &&
       app->host->fw_has_cap(app->host->app_ctx, 'C')) {
        view_dispatcher_send_custom_event(app->host->view_dispatcher, G5_EVT_GATT_PROBE);
        return true;
    }
    if(event->type == InputTypeShort && event->key == InputKeyRight) {
        view_dispatcher_send_custom_event(app->host->view_dispatcher, G5_EVT_BLE_RAW);
        return true;
    }
    if(event->type == InputTypeShort && (event->key == InputKeyUp || event->key == InputKeyLeft)) {
        view_dispatcher_send_custom_event(app->host->view_dispatcher, G5_EVT_RADAR_OPEN);
        return true;
    }
    return false; // all other keys (incl. Back) go to the dispatcher -> Back returns to the list
}

static void ble_info_scene_on_enter(void* context) {
    G5BleCtx* app = context;
    with_view_model(app->ble_info_view, BleInfoModel * m, { m->app = app; }, true);
    view_dispatcher_switch_to_view(
        app->host->view_dispatcher, app->host->ble_view_ids[G5_BLE_VIEW_INFO]);
}
static bool ble_info_scene_on_event(void* context, SceneManagerEvent event) {
    G5BleCtx* app = context;
    if(event.type == SceneManagerEventTypeCustom && event.event == G5_EVT_GATT_PROBE) {
        app->host->ble_next_scene(app->host->app_ctx, G5_BLE_SCENE_GATT_PROBE);
        return true;
    }
    if(event.type == SceneManagerEventTypeCustom && event.event == G5_EVT_BLE_RAW) {
        app->host->ble_next_scene(app->host->app_ctx, G5_BLE_SCENE_RAW);
        return true;
    }
    if(event.type == SceneManagerEventTypeCustom && event.event == G5_EVT_RADAR_OPEN) {
        if(!app->host->fw_is_official(app->host->app_ctx)) {
            return true;
        }
        if(app->data_mutex &&
           furi_mutex_acquire(app->data_mutex, FuriWaitForever) == FuriStatusOk) {
            char addr_copy[18] = {0};
            char name_copy[24] = {0};
            bool valid = false;
            if(app->bleList && app->selectedBle >= 0 && app->selectedBle < app->bleCount) {
                const BLEDeviceDetails* d = &app->bleList[app->selectedBle];
                strncpy(addr_copy, d->addr, sizeof(addr_copy) - 1);
                if(d->name[0] && strcmp(d->name, "-") != 0) {
                    strncpy(name_copy, d->name, sizeof(name_copy) - 1);
                }
                valid = true;
            }
            furi_mutex_release(app->data_mutex);
            if(valid) {
                app->host->open_ble_radar(
                    app->host->app_ctx, addr_copy, name_copy[0] ? name_copy : NULL);
            }
        }
        return true;
    }
    return false;
}
static void ble_info_scene_on_exit(void* context) {
    UNUSED(context);
}

// ============================ 5Ghost ②: GATT active recon =====================
// BLE central connect + service fingerprint for the BLE detail card's selected device.
// gatt_probe_scene_on_enter sends BLEGATTPROBE and blocks on loadingView (mirrors
// ble_scan_scene_on_enter), then switches to gattView IN THE SAME SCENE (no next_scene)
// to show the result; Back from gattView returns to the BLE detail card.
#define GATT_VIEW_ROWS 4 // visible content rows below the header (tune on hardware)
#define GATT_VIEW_TOP  22 // y of the first content row

// Number of scrollable content rows in the gattView result body: Device Info fields that
// are present + SVC hits, or 1 for the "no known services" fallback. The error card has
// no scrollable rows. Shared by the draw and input callbacks so Up/Down bounds always
// match what's rendered.
static int gatt_result_row_count(G5BleCtx* app) {
    if(app->gatt_err[0]) return 0;
    int n = 0;
    if(app->gatt_info_name[0]) n++;
    if(app->gatt_info_mfg[0]) n++;
    if(app->gatt_info_model[0]) n++;
    if(app->gatt_info_fw[0]) n++;
    n += app->gatt_svc_count;
    if(n == 0) n = 1; // "No known services found" fallback row
    return n;
}

// Render content row `i` (0-based, same order gatt_result_row_count counts: Device Info
// fields first, then SVC hits by label) into out[out_sz].
static void gatt_result_row_text(G5BleCtx* app, int i, char* out, size_t out_sz) {
    if(app->gatt_info_name[0]) {
        if(i == 0) {
            snprintf(out, out_sz, "Name: %s", app->gatt_info_name);
            return;
        }
        i--;
    }
    if(app->gatt_info_mfg[0]) {
        if(i == 0) {
            snprintf(out, out_sz, "Mfg: %s", app->gatt_info_mfg);
            return;
        }
        i--;
    }
    if(app->gatt_info_model[0]) {
        if(i == 0) {
            snprintf(out, out_sz, "Model: %s", app->gatt_info_model);
            return;
        }
        i--;
    }
    if(app->gatt_info_fw[0]) {
        if(i == 0) {
            snprintf(out, out_sz, "FW: %s", app->gatt_info_fw);
            return;
        }
        i--;
    }
    if(i < app->gatt_svc_count) {
        snprintf(out, out_sz, "SVC: %s", app->gatt_svcs[i].label);
        return;
    }
    snprintf(out, out_sz, "No known services found");
}

static void gatt_view_draw_locked(Canvas* canvas, BleListModel* m, G5BleCtx* app) {
    if(!app->bleList || app->selectedBle < 0 || app->selectedBle >= app->bleCount) {
        app->host->ui_header(canvas, "GATT PROBE", NULL);
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str_aligned(canvas, 64, 38, AlignCenter, AlignCenter, "No device");
        return;
    }
    BLEDeviceDetails* d = &app->bleList[app->selectedBle];

    // header: advertised name if any, else the MAC (this card is about the GATT profile,
    // not the BLE advert, so no vendor fallback here unlike ble_info_draw_callback).
    char title[24];
    title[0] = '\0';
    if(d->name[0] && strcmp(d->name, "-") != 0) app->host->ui_ssid(d->name, title, sizeof(title));
    if(!title[0]) {
        strncpy(title, d->addr, sizeof(title) - 1);
        title[sizeof(title) - 1] = '\0';
    }
    app->host->ui_header(canvas, title, NULL);
    canvas_set_font(canvas, FontSecondary);

    if(app->gatt_err[0]) {
        const char* msg;
        if(strcmp(app->gatt_err, "notfound") == 0)
            msg = "Target not found";
        else if(strcmp(app->gatt_err, "conntimeout") == 0)
            msg = "Not connectable";
        else if(strcmp(app->gatt_err, "disctimeout") == 0)
            msg = "Discovery timeout";
        else if(strcmp(app->gatt_err, "args") == 0)
            msg = "Bad request";
        else if(strcmp(app->gatt_err, "timeout") == 0)
            msg = "No response (timeout)";
        else
            msg = app->gatt_err; // unknown code: show the raw token (bounded, gatt_err[16])
        canvas_draw_str_aligned(canvas, 64, 38, AlignCenter, AlignCenter, msg);
        return;
    }

    int total = gatt_result_row_count(app);
    for(int i = m->top; i < total && i < m->top + GATT_VIEW_ROWS; i++) {
        char row[48]; // stack-bounded: FAP has a 2KB stack, one row at a time, never accumulated
        gatt_result_row_text(app, i, row, sizeof(row));
        while(row[0] && canvas_string_width(canvas, row) > 122)
            row[strlen(row) - 1] = '\0';
        canvas_draw_str(canvas, 4, GATT_VIEW_TOP + (i - m->top) * 10, row);
    }

    canvas_set_color(canvas, ColorBlack);
    if(total > GATT_VIEW_ROWS)
        elements_scrollbar_pos(
            canvas, 125, GATT_VIEW_TOP - 8, 64 - (GATT_VIEW_TOP - 8), m->top, total);
}

static void gatt_view_draw_callback(Canvas* canvas, void* model) {
    BleListModel* m = model;
    G5BleCtx* app = m->app;
    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);
    if(!app || !app->host) return;
    bool locked = app->data_mutex &&
                  furi_mutex_acquire(app->data_mutex, FuriWaitForever) == FuriStatusOk;
    gatt_view_draw_locked(canvas, m, app);
    if(locked) furi_mutex_release(app->data_mutex);
}

static bool gatt_view_input_callback(InputEvent* event, void* context) {
    G5BleCtx* app = context;
    if(event->type != InputTypeShort && event->type != InputTypeRepeat) return false;
    if(event->key != InputKeyUp && event->key != InputKeyDown) return false; // Back -> dispatcher

    int total = gatt_result_row_count(app);
    int max_top = (total > GATT_VIEW_ROWS) ? total - GATT_VIEW_ROWS : 0;
    bool handled = false;
    with_view_model(
        app->gatt_view,
        BleListModel * m,
        {
            if(event->key == InputKeyUp) {
                if(m->top > 0) m->top--;
                handled = true;
            } else if(event->key == InputKeyDown) {
                if(m->top < max_top) m->top++;
                handled = true;
            }
        },
        true);
    return handled;
}

static void gatt_probe_scene_on_enter(void* context) {
    G5BleCtx* app = context;
    char addr_copy[18] = {0};
    bool has_target = false;

    // Clear previous probe state & validate target under data_mutex BEFORE sending BLEGATTPROBE.
    if(app->data_mutex && furi_mutex_acquire(app->data_mutex, FuriWaitForever) == FuriStatusOk) {
        app->gatt_svc_count = 0;
        app->gatt_result_svc = 0;
        app->gatt_info_name[0] = '\0';
        app->gatt_info_mfg[0] = '\0';
        app->gatt_info_model[0] = '\0';
        app->gatt_info_fw[0] = '\0';
        app->gatt_err[0] = '\0';
        app->gatt_timed_out = false;
        if(app->bleList && app->selectedBle >= 0 && app->selectedBle < app->bleCount) {
            strncpy(addr_copy, app->bleList[app->selectedBle].addr, sizeof(addr_copy) - 1);
            addr_copy[sizeof(addr_copy) - 1] = '\0';
            has_target = (addr_copy[0] != '\0');
        }
        if(has_target) {
            app->gatt_probe_finish = false;
            app->gatt_rx_open = true;
        } else {
            strncpy(app->gatt_err, "nodev", sizeof(app->gatt_err) - 1);
            app->gatt_rx_open = false;
        }
        furi_mutex_release(app->data_mutex);
    }

    if(!has_target) {
        with_view_model(
            app->gatt_view,
            BleListModel * m,
            {
                m->app = app;
                m->sel = 0;
                m->top = 0;
            },
            true);
        view_dispatcher_switch_to_view(
            app->host->view_dispatcher, app->host->ble_view_ids[G5_BLE_VIEW_GATT]);
        return;
    }

    view_dispatcher_switch_to_view(
        app->host->view_dispatcher, app->host->shared_view_ids[G5_SHARED_VIEW_LOADING]);

    char cmd[40];
    snprintf(cmd, sizeof(cmd), "BLEGATTPROBE %s\n", addr_copy);
    app->host->uart_send(app->host->app_ctx, cmd, strlen(cmd));

    // Probe worst case is ~31s: firmware retries the locate scan up to 2 rounds (8s each)
    // + connect up to 6s + discover up to 8s (default disc_secs). 68 x 500ms = 34s ceiling.
    int times = 0;
    while(app->gatt_probe_finish == false && times < 68) {
        app->host->led_pulse_state(app->host->app_ctx, G5_FLED_SCAN_GATT);
        furi_delay_ms(500);
        times++;
    }
    app->host->led_reset(app->host->app_ctx);

    if(app->data_mutex && furi_mutex_acquire(app->data_mutex, FuriWaitForever) == FuriStatusOk) {
        app->gatt_rx_open = false;
        app->gatt_timed_out = (app->gatt_probe_finish == false);
        if(app->gatt_timed_out && !app->gatt_err[0]) {
            strncpy(app->gatt_err, "timeout", sizeof(app->gatt_err) - 1);
            app->gatt_err[sizeof(app->gatt_err) - 1] = '\0';
        }
        furi_mutex_release(app->data_mutex);
    }

    with_view_model(
        app->gatt_view,
        BleListModel * m,
        {
            m->app = app;
            m->sel = 0;
            m->top = 0;
        },
        true);
    view_dispatcher_switch_to_view(
        app->host->view_dispatcher, app->host->ble_view_ids[G5_BLE_VIEW_GATT]);
}
static bool gatt_probe_scene_on_event(void* context, SceneManagerEvent event) {
    G5BleCtx* app = context;
    if(event.type == SceneManagerEventTypeBack) {
        app->host->ble_search_prev_scene(app->host->app_ctx, G5_BLE_SCENE_INFO);
        return true;
    }
    return false;
}
static void gatt_probe_scene_on_exit(void* context) {
    G5BleCtx* app = context;
    app->host->led_reset(app->host->app_ctx);
}
// ========================== end 5Ghost ②: GATT active recon ===================

// ============================ 5Ghost ③: raw-advert view ======================
// The BLE detail card's Right key opens this: the selected device's FULL raw advert
// bytes (firmware BLERAW: line) as a hex dump plus a per-AD-structure breakdown, with the
// 0xFEAA/0x41 service data called out as Google FMDN (④). Read-only, no UART — the bytes
// are already in bleList[selectedBle].raw. Scrolls with the BleListModel top index, same
// pattern as gattView. Back returns to the detail card (dispatcher).
#define BLE_RAW_VIEW_ROWS 3 // one row given to the Save/Replay hint at the bottom
#define BLE_RAW_VIEW_TOP \
    22 // y of the first content row — clears the header bar (was 16, overlapped)
#define BLE_RAW_HEX_PER_ROW 10 // advert bytes per hex row (20 chars ~ fits 128px)

// Short AD-type label for the breakdown (BT Core Spec CSS common data types).
static const char* ble_ad_type_name(uint8_t t) {
    switch(t) {
    case 0x01:
        return "Flags";
    case 0x02:
    case 0x03:
        return "UUID16";
    case 0x04:
    case 0x05:
        return "UUID32";
    case 0x06:
    case 0x07:
        return "UUID128";
    case 0x08:
    case 0x09:
        return "Name";
    case 0x0A:
        return "TxPower";
    case 0x16:
        return "SvcData";
    case 0xFF:
        return "MfgData";
    default:
        return "";
    }
}

// Count AD structures in raw[0..len). Bounded walk, same shape as fap_is_fmdn: a structure
// needs its length byte AND a type byte, so stop once the length byte was the last one.
static int ble_raw_ad_count(const uint8_t* raw, uint8_t len) {
    int n = 0;
    uint8_t pos = 0;
    while(pos < len) {
        uint8_t length = raw[pos++];
        if(length == 0 || pos >= len) break;
        n++;
        pos += length;
    }
    return n;
}

// Rows: [0] "Len: N" header, then hex rows, then one row per AD structure. 1 fallback row
// ("No raw data" / "No device") when nothing is available.
static int ble_raw_row_count(G5BleCtx* app) {
    if(app->selectedBle < 0 || app->selectedBle >= app->bleCount) return 1;
    const BLEDeviceDetails* d = &app->bleList[app->selectedBle];
    if(d->raw_len == 0) return 1;
    int hex_rows = (d->raw_len + BLE_RAW_HEX_PER_ROW - 1) / BLE_RAW_HEX_PER_ROW;
    return 1 + hex_rows + ble_raw_ad_count(d->raw, d->raw_len);
}

// Render content row i (0-based) into out[out_sz], matching ble_raw_row_count's order.
static void ble_raw_row_text(G5BleCtx* app, int i, char* out, size_t out_sz) {
    if(app->selectedBle < 0 || app->selectedBle >= app->bleCount) {
        snprintf(out, out_sz, "No device");
        return;
    }
    const BLEDeviceDetails* d = &app->bleList[app->selectedBle];
    if(d->raw_len == 0) {
        snprintf(out, out_sz, "No raw data");
        return;
    }
    if(i == 0) {
        snprintf(out, out_sz, "Len: %u bytes", d->raw_len);
        return;
    }
    i--;
    int hex_rows = (d->raw_len + BLE_RAW_HEX_PER_ROW - 1) / BLE_RAW_HEX_PER_ROW;
    if(i < hex_rows) {
        int start = i * BLE_RAW_HEX_PER_ROW;
        int off = 0;
        for(int b = start; b < start + BLE_RAW_HEX_PER_ROW && b < d->raw_len; b++)
            off += snprintf(out + off, out_sz - off, "%02X", d->raw[b]);
        return;
    }
    i -= hex_rows;
    // i-th AD structure — same bounded walk as ble_raw_ad_count.
    uint8_t pos = 0;
    int k = 0;
    while(pos < d->raw_len) {
        uint8_t length = d->raw[pos++];
        if(length == 0 || pos >= d->raw_len) break;
        if(k == i) {
            uint8_t type = d->raw[pos];
            bool ib = (pos + length) <= d->raw_len; // full structure in-bounds -> fields safe
            if(type == 0x16 && length >= 4 && ib) {
                uint16_t uuid = (uint16_t)d->raw[pos + 1] | ((uint16_t)d->raw[pos + 2] << 8);
                uint8_t frame = d->raw[pos + 3];
                if(uuid == 0xFEAA && frame == 0x41)
                    snprintf(out, out_sz, "SvcData %04X f=%02X FMDN", uuid, frame);
                else
                    snprintf(out, out_sz, "SvcData %04X f=%02X", uuid, frame);
            } else if(type == 0xFF && length >= 3 && ib) {
                uint16_t cid = (uint16_t)d->raw[pos + 1] | ((uint16_t)d->raw[pos + 2] << 8);
                snprintf(out, out_sz, "MfgData %04X", cid);
            } else {
                snprintf(out, out_sz, "%02X %s", type, ble_ad_type_name(type));
            }
            return;
        }
        k++;
        pos += length;
    }
    snprintf(out, out_sz, "-");
}

static void ble_raw_view_draw_locked(Canvas* canvas, BleListModel* m, G5BleCtx* app) {
    char title[24];
    if(app->bleList && app->selectedBle >= 0 && app->selectedBle < app->bleCount) {
        const BLEDeviceDetails* d = &app->bleList[app->selectedBle];
        if(d->name[0] && strcmp(d->name, "-") != 0)
            app->host->ui_ssid(d->name, title, sizeof(title));
        else {
            strncpy(title, d->addr, sizeof(title) - 1);
            title[sizeof(title) - 1] = '\0';
        }
    } else {
        strcpy(title, "RAW ADV");
    }
    app->host->ui_header(canvas, title, NULL);
    canvas_set_font(canvas, FontSecondary);

    int total = ble_raw_row_count(app);
    for(int i = m->top; i < total && i < m->top + BLE_RAW_VIEW_ROWS; i++) {
        char row[48]; // stack-bounded, one row at a time (FAP 2KB stack), same as gattView
        ble_raw_row_text(app, i, row, sizeof(row));
        while(row[0] && canvas_string_width(canvas, row) > 122)
            row[strlen(row) - 1] = '\0';
        canvas_draw_str(canvas, 4, BLE_RAW_VIEW_TOP + (i - m->top) * 10, row);
    }
    if(total > BLE_RAW_VIEW_ROWS)
        elements_scrollbar_pos(
            canvas, 125, BLE_RAW_VIEW_TOP - 8, 64 - (BLE_RAW_VIEW_TOP - 8), m->top, total);
    if(app && app->bleadv_note[0])
        canvas_draw_str(canvas, 4, 62, app->bleadv_note);
    else
        canvas_draw_str(canvas, 4, 62, "OK: Save");
}

static void ble_raw_view_draw_callback(Canvas* canvas, void* model) {
    BleListModel* m = model;
    G5BleCtx* app = m->app;
    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);
    if(!app || !app->host) return;
    bool locked = app->data_mutex &&
                  furi_mutex_acquire(app->data_mutex, FuriWaitForever) == FuriStatusOk;
    ble_raw_view_draw_locked(canvas, m, app);
    if(locked) furi_mutex_release(app->data_mutex);
}

static bool ble_raw_view_input_callback(InputEvent* event, void* context) {
    G5BleCtx* app = context;
    if(event->type == InputTypeShort && event->key == InputKeyOk) {
        view_dispatcher_send_custom_event(app->host->view_dispatcher, G5_EVT_BLEADV_SAVE);
        return true;
    }
    if(event->type != InputTypeShort && event->type != InputTypeRepeat) return false;
    if(event->key != InputKeyUp && event->key != InputKeyDown) return false; // Back -> dispatcher

    int total = ble_raw_row_count(app);
    int max_top = (total > BLE_RAW_VIEW_ROWS) ? total - BLE_RAW_VIEW_ROWS : 0;
    bool handled = false;
    with_view_model(
        app->ble_raw_view,
        BleListModel * m,
        {
            if(event->key == InputKeyUp) {
                if(m->top > 0) m->top--;
                handled = true;
            } else if(event->key == InputKeyDown) {
                if(m->top < max_top) m->top++;
                handled = true;
            }
        },
        true);
    return handled;
}

static void bleadv_save_current(G5BleCtx* app);

static void ble_raw_scene_on_enter(void* context) {
    G5BleCtx* app = context;
    app->bleadv_note[0] = '\0';
    with_view_model(
        app->ble_raw_view,
        BleListModel * m,
        {
            m->app = app;
            m->sel = 0;
            m->top = 0;
        },
        true);
    view_dispatcher_switch_to_view(
        app->host->view_dispatcher, app->host->ble_view_ids[G5_BLE_VIEW_RAW]);
}
static bool ble_raw_scene_on_event(void* context, SceneManagerEvent event) {
    G5BleCtx* app = context;
    if(event.type == SceneManagerEventTypeCustom && event.event == G5_EVT_BLEADV_SAVE) {
        bleadv_save_current(app);
        with_view_model(app->ble_raw_view, BleListModel * m, { m->app = app; }, true);
        return true;
    }
    return false; // Back -> dispatcher pops back to the BLE detail card
}
static void ble_raw_scene_on_exit(void* context) {
    UNUSED(context);
}
// ========================== end 5Ghost ③: raw-advert view =====================

// ============================ issue #7: save and replay one advert ============
// Stores the BLERAW bytes already on the detail card. Replay is NONCONN from the
// board's own address (firmware BLEADV). The saved MAC/name is a label only.
#define BLEADV_PATH G5_PLUGIN_DATA_DIR "/bleadv.txt"

static bool bleadv_ensure_slots(G5BleCtx* app) {
    if(!app->bleadv_slots) app->bleadv_slots = calloc(BLEADV_SLOTS, sizeof(BleAdvSlot));
    return app->bleadv_slots != NULL;
}

static void bleadv_free_slots(G5BleCtx* app) {
    free(app->bleadv_slots);
    app->bleadv_slots = NULL;
    app->bleadv_slot_count = 0;
}

static bool bleadv_take_hex(const char* s, size_t n, char* out, size_t out_sz) {
    if(n < 2 || n > BLEADV_HEX_MAX || (n % 2) != 0 || n + 1 > out_sz) return false;
    for(size_t i = 0; i < n; i++) {
        if(hex_nib(s[i]) < 0) return false;
        out[i] = (s[i] >= 'a' && s[i] <= 'f') ? (char)(s[i] - 'a' + 'A') : s[i];
    }
    out[n] = '\0';
    return true;
}

static void bleadv_copy_label(const char* s, char* out, size_t out_sz) {
    size_t j = 0;
    while(*s == ' ')
        s++;
    for(; *s && *s != '\r' && j + 1 < out_sz && j < BLEADV_LABEL_MAX; s++) {
        char c = *s;
        if(c < 0x20 || c > 0x7e) c = '_';
        out[j++] = c;
    }
    if(j == 0) {
        snprintf(out, out_sz, "adv");
        return;
    }
    out[j] = '\0';
}

static void bleadv_load(G5BleCtx* app) {
    app->bleadv_slot_count = 0;
    if(!bleadv_ensure_slots(app)) return;
    const size_t filebuf_sz = BLEADV_SLOTS * 96;
    char* filebuf = malloc(filebuf_sz);
    if(!filebuf) return;
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);
    if(file && storage_file_open(file, BLEADV_PATH, FSAM_READ, FSOM_OPEN_EXISTING)) {
        size_t n = storage_file_read(file, filebuf, filebuf_sz - 1);
        filebuf[n] = '\0';
        storage_file_close(file);
        char* p = filebuf;
        while(*p && app->bleadv_slot_count < BLEADV_SLOTS) {
            char* eol = strchr(p, '\n');
            if(eol) *eol = '\0';
            char* sp = strchr(p, ' ');
            size_t hl = sp ? (size_t)(sp - p) : strlen(p);
            BleAdvSlot* slot = &app->bleadv_slots[app->bleadv_slot_count];
            if(bleadv_take_hex(p, hl, slot->hex, sizeof(slot->hex))) {
                if(sp)
                    bleadv_copy_label(sp + 1, slot->label, sizeof(slot->label));
                else
                    snprintf(slot->label, sizeof(slot->label), "adv");
                app->bleadv_slot_count++;
            }
            if(!eol) break;
            p = eol + 1;
        }
    }
    if(file) storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
    free(filebuf);
}

static void bleadv_save_current(G5BleCtx* app) {
    if(app->selectedBle < 0 || app->selectedBle >= app->bleCount) {
        snprintf(app->bleadv_note, sizeof(app->bleadv_note), "No device");
        return;
    }
    const BLEDeviceDetails* d = &app->bleList[app->selectedBle];
    if(d->raw_len == 0 || d->raw_len > 31) {
        snprintf(app->bleadv_note, sizeof(app->bleadv_note), "No raw");
        return;
    }
    char hex[BLEADV_HEX_MAX + 1];
    size_t off = 0;
    for(uint8_t i = 0; i < d->raw_len && off + 2 < sizeof(hex); i++)
        off += snprintf(hex + off, sizeof(hex) - off, "%02X", d->raw[i]);
    bleadv_load(app);
    for(int i = 0; i < app->bleadv_slot_count; i++) {
        if(strcmp(app->bleadv_slots[i].hex, hex) == 0) {
            snprintf(app->bleadv_note, sizeof(app->bleadv_note), "Already saved");
            return;
        }
    }
    if(app->bleadv_slot_count >= BLEADV_SLOTS) {
        snprintf(app->bleadv_note, sizeof(app->bleadv_note), "Full (16)");
        return;
    }
    char label[BLEADV_LABEL_MAX + 1];
    const char* src = (d->name[0] && strcmp(d->name, "-") != 0) ? d->name : d->addr;
    bleadv_copy_label(src, label, sizeof(label));
    char line[96];
    snprintf(line, sizeof(line), "%s %s\n", hex, label);
    Storage* storage = furi_record_open(RECORD_STORAGE);
    storage_simply_mkdir(storage, G5_PLUGIN_DATA_DIR);
    File* file = storage_file_alloc(storage);
    bool ok = storage_file_open(file, BLEADV_PATH, FSAM_WRITE, FSOM_OPEN_APPEND);
    if(!ok) ok = storage_file_open(file, BLEADV_PATH, FSAM_WRITE, FSOM_CREATE_ALWAYS);
    if(ok) {
        storage_file_write(file, line, strlen(line));
        storage_file_close(file);
        snprintf(app->bleadv_note, sizeof(app->bleadv_note), "Saved");
    } else {
        snprintf(app->bleadv_note, sizeof(app->bleadv_note), "Save failed");
    }
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
}

static bool bleadv_normalize_hex(char* s, size_t cap) {
    size_t n = 0;
    while(s[n])
        n++;
    if(!bleadv_take_hex(s, n, s, cap)) return false;
    return true;
}

static bool bleadv_write_file(G5BleCtx* app) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    storage_simply_mkdir(storage, G5_PLUGIN_DATA_DIR);
    File* file = storage_file_alloc(storage);
    bool ok = storage_file_open(file, BLEADV_PATH, FSAM_WRITE, FSOM_CREATE_ALWAYS);
    if(ok) {
        for(int i = 0; i < app->bleadv_slot_count; i++) {
            char line[96];
            int n = snprintf(
                line,
                sizeof(line),
                "%s %s\n",
                app->bleadv_slots[i].hex,
                app->bleadv_slots[i].label);
            if(n > 0) storage_file_write(file, line, (uint16_t)n);
        }
        storage_file_close(file);
    }
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
    return ok;
}

static void bleadv_lib_cb(void* context, uint32_t index) {
    G5BleCtx* app = context;
    const uint32_t hex_i = (uint32_t)app->bleadv_slot_count;
    const uint32_t del_i = hex_i + 1;
    if(index == hex_i) {
        app->host->ble_next_scene(app->host->app_ctx, G5_BLE_SCENE_ADV_HEX);
        return;
    }
    if(app->bleadv_slot_count > 0 && index == del_i) {
        app->host->ble_next_scene(app->host->app_ctx, G5_BLE_SCENE_ADV_DEL);
        return;
    }
    if(index >= hex_i) return;
    snprintf(app->bleadv_hex, sizeof(app->bleadv_hex), "%s", app->bleadv_slots[index].hex);
    snprintf(app->bleadv_label, sizeof(app->bleadv_label), "%s", app->bleadv_slots[index].label);
    app->host->ble_next_scene(app->host->app_ctx, G5_BLE_SCENE_ADV_DUR);
}

static void bleadv_del_pick_cb(void* context, uint32_t index) {
    G5BleCtx* app = context;
    if(index >= (uint32_t)app->bleadv_slot_count) return;
    app->bleadv_del = (int)index;
    snprintf(app->bleadv_label, sizeof(app->bleadv_label), "%s", app->bleadv_slots[index].label);
    app->host->ble_next_scene(app->host->app_ctx, G5_BLE_SCENE_ADV_DEL_ASK);
}

static void bleadv_del_ask_cb(void* context, uint32_t index) {
    UNUSED(index);
    G5BleCtx* app = context;
    view_dispatcher_send_custom_event(app->host->view_dispatcher, G5_EVT_BLEADV_DEL);
}

static void bleadv_dur_cb(void* context, uint32_t index) {
    G5BleCtx* app = context;
    const int secs[] = {30, 60, 120};
    app->bleadv_secs = (index < 3) ? secs[index] : 30;
    app->host->ble_next_scene(app->host->app_ctx, G5_BLE_SCENE_ADV_RUN);
}

static void bleadv_hex_cb(void* context) {
    G5BleCtx* app = context;
    scene_manager_handle_custom_event(app->host->scene_manager, G5_EVT_BLEADV_HEX);
}

static void bleadv_run_draw(G5BleCtx* app) {
    bool unsupported = false;
    bool done = false;
    if(app->data_mutex && furi_mutex_acquire(app->data_mutex, FuriWaitForever) == FuriStatusOk) {
        unsupported = app->bleadv_unsupported;
        done = app->bleadv_done;
        furi_mutex_release(app->data_mutex);
    }
    widget_reset(app->host->widget);
    if(unsupported) {
        widget_add_string_element(
            app->host->widget, 64, 14, AlignCenter, AlignTop, FontPrimary, "No BLEADV");
        widget_add_string_element(
            app->host->widget, 64, 32, AlignCenter, AlignTop, FontSecondary, "Firmware too old");
        widget_add_string_element(
            app->host->widget, 64, 46, AlignCenter, AlignTop, FontSecondary, "Back");
        return;
    }
    if(done) {
        widget_add_string_element(
            app->host->widget, 64, 14, AlignCenter, AlignTop, FontPrimary, "Replay done");
        widget_add_string_element(
            app->host->widget, 64, 32, AlignCenter, AlignTop, FontSecondary, "Radio released");
        widget_add_string_element(
            app->host->widget, 64, 46, AlignCenter, AlignTop, FontSecondary, "Back");
        return;
    }
    widget_add_string_element(
        app->host->widget, 64, 6, AlignCenter, AlignTop, FontPrimary, "Replay TX");
    widget_add_string_element(
        app->host->widget, 64, 20, AlignCenter, AlignTop, FontSecondary, app->bleadv_label);
    widget_add_string_element(
        app->host->widget, 64, 32, AlignCenter, AlignTop, FontSecondary, "Board address");
    char line[24];
    snprintf(line, sizeof(line), "Broadcasting %ds", app->bleadv_secs);
    widget_add_string_element(
        app->host->widget, 64, 44, AlignCenter, AlignTop, FontSecondary, line);
    widget_add_string_element(
        app->host->widget, 64, 56, AlignCenter, AlignTop, FontSecondary, "Back sends STOP");
}

static void ble_adv_lib_scene_on_enter(void* context) {
    G5BleCtx* app = context;
    bleadv_load(app);
    submenu_reset(app->host->submenu);
    submenu_set_header(app->host->submenu, "Saved adverts");
    for(int i = 0; i < app->bleadv_slot_count; i++)
        submenu_add_item(app->host->submenu, app->bleadv_slots[i].label, i, bleadv_lib_cb, app);
    submenu_add_item(
        app->host->submenu, "Custom hex", (uint32_t)app->bleadv_slot_count, bleadv_lib_cb, app);
    if(app->bleadv_slot_count > 0) {
        submenu_add_item(
            app->host->submenu, "Delete", (uint32_t)app->bleadv_slot_count + 1, bleadv_lib_cb, app);
    }
    view_dispatcher_switch_to_view(
        app->host->view_dispatcher, app->host->shared_view_ids[G5_SHARED_VIEW_SUBMENU]);
}
static bool ble_adv_lib_scene_on_event(void* context, SceneManagerEvent event) {
    UNUSED(context);
    UNUSED(event);
    return false;
}
static void ble_adv_lib_scene_on_exit(void* context) {
    UNUSED(context);
}

static void ble_adv_del_scene_on_enter(void* context) {
    G5BleCtx* app = context;
    bleadv_load(app);
    submenu_reset(app->host->submenu);
    submenu_set_header(app->host->submenu, "Delete");
    for(int i = 0; i < app->bleadv_slot_count; i++)
        submenu_add_item(
            app->host->submenu, app->bleadv_slots[i].label, (uint32_t)i, bleadv_del_pick_cb, app);
    view_dispatcher_switch_to_view(
        app->host->view_dispatcher, app->host->shared_view_ids[G5_SHARED_VIEW_SUBMENU]);
}
static bool ble_adv_del_scene_on_event(void* context, SceneManagerEvent event) {
    UNUSED(context);
    UNUSED(event);
    return false;
}
static void ble_adv_del_scene_on_exit(void* context) {
    UNUSED(context);
}

static void ble_adv_del_ask_scene_on_enter(void* context) {
    G5BleCtx* app = context;
    submenu_reset(app->host->submenu);
    submenu_set_header(app->host->submenu, app->bleadv_label);
    submenu_add_item(app->host->submenu, "Delete", 0, bleadv_del_ask_cb, app);
    view_dispatcher_switch_to_view(
        app->host->view_dispatcher, app->host->shared_view_ids[G5_SHARED_VIEW_SUBMENU]);
}
static bool ble_adv_del_ask_scene_on_event(void* context, SceneManagerEvent event) {
    G5BleCtx* app = context;
    if(event.type != SceneManagerEventTypeCustom || event.event != G5_EVT_BLEADV_DEL) return false;
    bleadv_load(app);
    int idx = app->bleadv_del;
    if(idx >= 0 && idx < app->bleadv_slot_count) {
        for(int i = idx; i < app->bleadv_slot_count - 1; i++)
            app->bleadv_slots[i] = app->bleadv_slots[i + 1];
        app->bleadv_slot_count--;
        bleadv_write_file(app);
    }
    app->bleadv_del = -1;
    app->host->ble_search_prev_scene(app->host->app_ctx, G5_BLE_SCENE_ADV_LIB);
    return true;
}
static void ble_adv_del_ask_scene_on_exit(void* context) {
    UNUSED(context);
}

static void ble_adv_hex_scene_on_enter(void* context) {
    G5BleCtx* app = context;
    text_input_reset(app->host->text_input);
    text_input_set_header_text(app->host->text_input, "Even hex, 1-31 bytes");
    text_input_set_result_callback(
        app->host->text_input, bleadv_hex_cb, app, app->bleadv_hex, sizeof(app->bleadv_hex), false);
    view_dispatcher_switch_to_view(
        app->host->view_dispatcher, app->host->shared_view_ids[G5_SHARED_VIEW_TEXT_INPUT]);
}
static bool ble_adv_hex_scene_on_event(void* context, SceneManagerEvent event) {
    G5BleCtx* app = context;
    if(event.type == SceneManagerEventTypeCustom && event.event == G5_EVT_BLEADV_HEX) {
        if(!bleadv_normalize_hex(app->bleadv_hex, sizeof(app->bleadv_hex))) {
            text_input_set_header_text(app->host->text_input, "Even hex, 1-31 bytes");
            return true;
        }
        snprintf(app->bleadv_label, sizeof(app->bleadv_label), "Custom");
        app->host->ble_next_scene(app->host->app_ctx, G5_BLE_SCENE_ADV_DUR);
        return true;
    }
    return false;
}
static void ble_adv_hex_scene_on_exit(void* context) {
    G5BleCtx* app = context;
    text_input_reset(app->host->text_input);
}

static void ble_adv_dur_scene_on_enter(void* context) {
    G5BleCtx* app = context;
    submenu_reset(app->host->submenu);
    submenu_set_header(app->host->submenu, "Board address");
    submenu_add_item(app->host->submenu, "30 sec", 0, bleadv_dur_cb, app);
    submenu_add_item(app->host->submenu, "60 sec", 1, bleadv_dur_cb, app);
    submenu_add_item(app->host->submenu, "120 sec", 2, bleadv_dur_cb, app);
    view_dispatcher_switch_to_view(
        app->host->view_dispatcher, app->host->shared_view_ids[G5_SHARED_VIEW_SUBMENU]);
}
static bool ble_adv_dur_scene_on_event(void* context, SceneManagerEvent event) {
    UNUSED(context);
    UNUSED(event);
    return false;
}
static void ble_adv_dur_scene_on_exit(void* context) {
    UNUSED(context);
}

static void ble_adv_run_scene_on_enter(void* context) {
    G5BleCtx* app = context;
    if(app->data_mutex && furi_mutex_acquire(app->data_mutex, FuriWaitForever) == FuriStatusOk) {
        app->bleadv_waiting = true;
        app->bleadv_done = false;
        app->bleadv_unsupported = false;
        furi_mutex_release(app->data_mutex);
    }
    bleadv_run_draw(app);
    view_dispatcher_switch_to_view(
        app->host->view_dispatcher, app->host->shared_view_ids[G5_SHARED_VIEW_WIDGET]);
    char cmd[80];
    int n = snprintf(cmd, sizeof(cmd), "BLEADV %s %d\n", app->bleadv_hex, app->bleadv_secs);
    if(n > 0 && (size_t)n < sizeof(cmd)) {
        app->host->uart_send(app->host->app_ctx, cmd, (size_t)n);
        app->host->led_set_state(app->host->app_ctx, G5_FLED_ATTACK_BLE_ADV, 0u);
    }
}
static bool ble_adv_run_scene_on_event(void* context, SceneManagerEvent event) {
    G5BleCtx* app = context;
    if(event.type == SceneManagerEventTypeBack) {
        // on_exit sends STOP. Land on Saved, not the duration page.
        app->host->ble_search_prev_scene(app->host->app_ctx, G5_BLE_SCENE_ADV_LIB);
        return true;
    }
    if(event.type == SceneManagerEventTypeCustom &&
       (event.event == G5_EVT_BLEADV_DONE || event.event == G5_EVT_BLEADV_FAIL)) {
        app->host->led_reset(app->host->app_ctx);
        bleadv_run_draw(app);
        return true;
    }
    return false;
}
static void ble_adv_run_scene_on_exit(void* context) {
    G5BleCtx* app = context;
    bool need_stop = false;
    if(app->data_mutex && furi_mutex_acquire(app->data_mutex, FuriWaitForever) == FuriStatusOk) {
        need_stop = (app->bleadv_waiting && !app->bleadv_done);
        app->bleadv_waiting = false;
        furi_mutex_release(app->data_mutex);
    }
    if(need_stop) app->host->uart_send(app->host->app_ctx, "STOP\n", 5);
    app->host->led_reset(app->host->app_ctx);
    widget_reset(app->host->widget);
}
// ========================== end issue #7 =====================================

/* ── UART worker line handler (invoked under host plugin_rx_mutex) ───────────
 * NEVER calls view_dispatcher_send_custom_event while holding plugin_rx_mutex
 * (avoids AB-BA deadlock with main thread teardown); sets *out_custom_event instead. */
static bool ble_plugin_on_uart_line(void* raw_ctx, const char* line, uint32_t* out_custom_event) {
    G5BleCtx* app = raw_ctx;
    if(!app || !line) return false;
    if(out_custom_event) *out_custom_event = 0u;

    if(strncmp(line, "BLE:OK", 6) == 0) {
        if(app->host->ble_rx_on_ok(app->host->app_ctx, out_custom_event)) {
            app->ble_scan_finish = true;
        }
        return true;
    }

    if(strncmp(line, "BLE:", 4) == 0) {
        const char* p = line + 4;
        const char* sep[5];
        int ns = 0;
        for(const char* c = p; *c && ns < 5; c++) {
            if(*c == '|') sep[ns++] = c;
        }
        if(ns == 5) {
            BLEDeviceDetails d;
            memset(&d, 0, sizeof(d));
            d.idx = atoi(p);
            d.type = (sep[1] > sep[0] + 1) ? sep[0][1] : '.';
            size_t al = (size_t)(sep[2] - (sep[1] + 1));
            if(al >= sizeof(d.addr)) al = sizeof(d.addr) - 1;
            memcpy(d.addr, sep[1] + 1, al);
            d.addr[al] = '\0';
            d.rssi = atoi(sep[2] + 1);
            d.mfg = (unsigned)strtoul(sep[3] + 1, NULL, 16);
            size_t nl = strlen(sep[4] + 1);
            if(nl >= sizeof(d.name)) nl = sizeof(d.name) - 1;
            memcpy(d.name, sep[4] + 1, nl);
            d.name[nl] = '\0';

            bool updated = false;
            int live_count = 0;
            /* Check gate INSIDE data_mutex (lock order: plugin_rx_mutex -> data_mutex -> ap_lines_mutex)
             * so main-thread ble_rx_set_open(false) + ble_data_barrier() eliminates TOCTOU. */
            if(app->data_mutex &&
               furi_mutex_acquire(app->data_mutex, FuriWaitForever) == FuriStatusOk) {
                if(app->host->ble_rx_accepts_data(app->host->app_ctx)) {
                    int found = -1;
                    for(int i = 0; i < app->bleCount; i++) {
                        if(strcmp(app->bleList[i].addr, d.addr) == 0) {
                            found = i;
                            break;
                        }
                    }
                    if(found >= 0) {
                        BLEDeviceDetails* e = &app->bleList[found];
                        e->rssi = d.rssi;
                        if(d.type != '.') e->type = d.type;
                        if(d.mfg) e->mfg = d.mfg;
                        if(d.name[0] && strcmp(d.name, "-") != 0) {
                            strncpy(e->name, d.name, sizeof(e->name) - 1);
                            e->name[sizeof(e->name) - 1] = '\0';
                        }
                        e->seen++;
                        app->last_ble_index = found;
                    } else {
                        d.seen = 1;
                        d.idx = app->bleCount;
                        BLEDeviceDetails* grown = realloc(
                            app->bleList, sizeof(BLEDeviceDetails) * (size_t)(app->bleCount + 1));
                        if(grown) {
                            app->bleList = grown;
                            app->bleList[app->bleCount] = d;
                            app->last_ble_index = app->bleCount;
                            app->bleCount++;
                        } else {
                            app->last_ble_index = -1;
                        }
                    }
                    live_count = app->bleCount;
                    updated = true;
                }
                furi_mutex_release(app->data_mutex);
            }
            if(updated) {
                app->host->ble_set_live_count(app->host->app_ctx, live_count);
            }
        }
        return true;
    }

    if(strncmp(line, "BLERAW:", 7) == 0) {
        if(app->data_mutex &&
           furi_mutex_acquire(app->data_mutex, FuriWaitForever) == FuriStatusOk) {
            if(app->host->ble_rx_accepts_data(app->host->app_ctx) && app->last_ble_index >= 0 &&
               app->last_ble_index < app->bleCount && app->bleList) {
                const char* h = line + 7;
                BLEDeviceDetails* e = &app->bleList[app->last_ble_index];
                uint8_t n = 0;
                int hi = 0;
                int lo = 0;
                while(n < 31 && (hi = hex_nib(h[0])) >= 0 && (lo = hex_nib(h[1])) >= 0) {
                    e->raw[n++] = (uint8_t)((hi << 4) | lo);
                    h += 2;
                }
                e->raw_len = n;
            }
            furi_mutex_release(app->data_mutex);
        }
        return true;
    }

    if(strncmp(line, "GATT:OK", 7) == 0) {
        if(app->data_mutex &&
           furi_mutex_acquire(app->data_mutex, FuriWaitForever) == FuriStatusOk) {
            if(app->gatt_rx_open) {
                const char* eq = strchr(line + 7, '=');
                app->gatt_result_svc = eq ? atoi(eq + 1) : 0;
                app->gatt_probe_finish = true;
            }
            furi_mutex_release(app->data_mutex);
        }
        return true;
    }

    if(strncmp(line, "ERR:GATT:", 9) == 0) {
        if(app->data_mutex &&
           furi_mutex_acquire(app->data_mutex, FuriWaitForever) == FuriStatusOk) {
            if(app->gatt_rx_open) {
                strncpy(app->gatt_err, line + 9, sizeof(app->gatt_err) - 1);
                app->gatt_err[sizeof(app->gatt_err) - 1] = '\0';
                app->gatt_probe_finish = true;
            }
            furi_mutex_release(app->data_mutex);
        }
        return true;
    }

    if(strncmp(line, "GATT:SVC ", 9) == 0) {
        if(app->data_mutex &&
           furi_mutex_acquire(app->data_mutex, FuriWaitForever) == FuriStatusOk) {
            if(app->gatt_rx_open) {
                const char* p = line + 9;
                const char* sp = strchr(p, ' ');
                if(sp && app->gatt_svc_count < 8) {
                    size_t ll = (size_t)(sp - p);
                    GattSvcHit* hit = &app->gatt_svcs[app->gatt_svc_count];
                    if(ll >= sizeof(hit->label)) ll = sizeof(hit->label) - 1;
                    memcpy(hit->label, p, ll);
                    hit->label[ll] = '\0';
                    strncpy(hit->uuid, sp + 1, sizeof(hit->uuid) - 1);
                    hit->uuid[sizeof(hit->uuid) - 1] = '\0';
                    app->gatt_svc_count++;
                }
            }
            furi_mutex_release(app->data_mutex);
        }
        return true;
    }

    if(strncmp(line, "GATT:INFO ", 10) == 0) {
        if(app->data_mutex &&
           furi_mutex_acquire(app->data_mutex, FuriWaitForever) == FuriStatusOk) {
            if(app->gatt_rx_open) {
                const char* p = line + 10;
                const char* eq = strchr(p, '=');
                if(eq && eq[1] == '"') {
                    size_t kl = (size_t)(eq - p);
                    const char* vs = eq + 2;
                    const char* ve = strchr(vs, '"');
                    size_t vl = ve ? (size_t)(ve - vs) : strlen(vs);
                    char val[40];
                    if(vl >= sizeof(val)) vl = sizeof(val) - 1;
                    memcpy(val, vs, vl);
                    val[vl] = '\0';
                    if(kl == 4 && memcmp(p, "name", 4) == 0) {
                        strncpy(app->gatt_info_name, val, sizeof(app->gatt_info_name) - 1);
                        app->gatt_info_name[sizeof(app->gatt_info_name) - 1] = '\0';
                    } else if(kl == 3 && memcmp(p, "mfg", 3) == 0) {
                        strncpy(app->gatt_info_mfg, val, sizeof(app->gatt_info_mfg) - 1);
                        app->gatt_info_mfg[sizeof(app->gatt_info_mfg) - 1] = '\0';
                    } else if(kl == 5 && memcmp(p, "model", 5) == 0) {
                        strncpy(app->gatt_info_model, val, sizeof(app->gatt_info_model) - 1);
                        app->gatt_info_model[sizeof(app->gatt_info_model) - 1] = '\0';
                    } else if(kl == 2 && memcmp(p, "fw", 2) == 0) {
                        strncpy(app->gatt_info_fw, val, sizeof(app->gatt_info_fw) - 1);
                        app->gatt_info_fw[sizeof(app->gatt_info_fw) - 1] = '\0';
                    }
                }
            }
            furi_mutex_release(app->data_mutex);
        }
        return true;
    }

    if(strncmp(line, "GATT:", 5) == 0) {
        return true;
    }

    if(strncmp(line, "BADBLEOK", 8) == 0) {
        app->badble_ack = true;
        return true;
    }

    if(strncmp(line, "BADBLE:", 7) == 0) {
        const char* r = line + 7;
        uint32_t evt = G5_EVT_BADBLE_UPDATE;
        if(app->data_mutex &&
           furi_mutex_acquire(app->data_mutex, FuriWaitForever) == FuriStatusOk) {
            if(strncmp(r, "OK", 2) == 0) {
                app->badble_running = false;
                app->badble_done = true;
                evt = G5_EVT_BADBLE_DONE;
            } else if(strncmp(r, "INJECT", 6) == 0) {
                app->badble_inject_count++;
                app->badble_last_fallback = (strstr(r, "fallback") != NULL);
            } else if(strncmp(r, "START", 5) == 0) {
                app->badble_running = true;
            } else {
                const char* cc = strstr(r, "conn=");
                const char* yy = strstr(r, "ready=");
                if(cc) app->badble_conn = atoi(cc + 5);
                if(yy) app->badble_notify_ready = atoi(yy + 6);
            }
            furi_mutex_release(app->data_mutex);
        }
        if(out_custom_event) *out_custom_event = evt;
        return true;
    }

    if(strncmp(line, "BLEADVTX:OK", 11) == 0) {
        if(app->data_mutex &&
           furi_mutex_acquire(app->data_mutex, FuriWaitForever) == FuriStatusOk) {
            app->bleadv_done = true;
            app->bleadv_waiting = false;
            furi_mutex_release(app->data_mutex);
        }
        if(out_custom_event) *out_custom_event = G5_EVT_BLEADV_DONE;
        return true;
    }

    if(strncmp(line, "BLEBEACON:OK", 12) == 0) {
        if(out_custom_event) *out_custom_event = G5_EVT_IBEACON_DONE;
        return true;
    }

    if(strncmp(line, "ERR:UNKNOWN", 11) == 0) {
        bool was_waiting = false;
        if(app->data_mutex &&
           furi_mutex_acquire(app->data_mutex, FuriWaitForever) == FuriStatusOk) {
            if(app->bleadv_waiting) {
                app->bleadv_unsupported = true;
                app->bleadv_waiting = false;
                was_waiting = true;
            }
            furi_mutex_release(app->data_mutex);
        }
        if(was_waiting) {
            if(out_custom_event) *out_custom_event = G5_EVT_BLEADV_FAIL;
            return true;
        }
    }

    return false;
}

/* ── Local scene table dispatch ───────────────────────────────────────────── */
static void (*const kBleSceneOnEnter[G5_BLE_SCENE_COUNT])(void*) = {
    [G5_BLE_SCENE_MENU] = ble_menu_scene_on_enter,
    [G5_BLE_SCENE_SCAN] = ble_scan_scene_on_enter,
    [G5_BLE_SCENE_LIST] = ble_list_scene_on_enter,
    [G5_BLE_SCENE_INFO] = ble_info_scene_on_enter,
    [G5_BLE_SCENE_GATT_PROBE] = gatt_probe_scene_on_enter,
    [G5_BLE_SCENE_RAW] = ble_raw_scene_on_enter,
    [G5_BLE_SCENE_ADV_LIB] = ble_adv_lib_scene_on_enter,
    [G5_BLE_SCENE_ADV_DEL] = ble_adv_del_scene_on_enter,
    [G5_BLE_SCENE_ADV_DEL_ASK] = ble_adv_del_ask_scene_on_enter,
    [G5_BLE_SCENE_ADV_HEX] = ble_adv_hex_scene_on_enter,
    [G5_BLE_SCENE_ADV_DUR] = ble_adv_dur_scene_on_enter,
    [G5_BLE_SCENE_ADV_RUN] = ble_adv_run_scene_on_enter,
    [G5_BLE_SCENE_IBEACON_DUR] = ibeacon_duration_scene_on_enter,
    [G5_BLE_SCENE_IBEACON_INPUT] = ibeacon_input_scene_on_enter,
    [G5_BLE_SCENE_IBEACON_BCAST] = ibeacon_broadcast_scene_on_enter,
    [G5_BLE_SCENE_BADBLE_CONFIG] = badble_config_scene_on_enter,
    [G5_BLE_SCENE_BADBLE_FILE] = badble_file_scene_on_enter,
    [G5_BLE_SCENE_BADBLE_RUN] = badble_run_scene_on_enter,
};

static bool (*const kBleSceneOnEvent[G5_BLE_SCENE_COUNT])(void*, SceneManagerEvent) = {
    [G5_BLE_SCENE_MENU] = ble_menu_scene_on_event,
    [G5_BLE_SCENE_SCAN] = ble_scan_scene_on_event,
    [G5_BLE_SCENE_LIST] = ble_list_scene_on_event,
    [G5_BLE_SCENE_INFO] = ble_info_scene_on_event,
    [G5_BLE_SCENE_GATT_PROBE] = gatt_probe_scene_on_event,
    [G5_BLE_SCENE_RAW] = ble_raw_scene_on_event,
    [G5_BLE_SCENE_ADV_LIB] = ble_adv_lib_scene_on_event,
    [G5_BLE_SCENE_ADV_DEL] = ble_adv_del_scene_on_event,
    [G5_BLE_SCENE_ADV_DEL_ASK] = ble_adv_del_ask_scene_on_event,
    [G5_BLE_SCENE_ADV_HEX] = ble_adv_hex_scene_on_event,
    [G5_BLE_SCENE_ADV_DUR] = ble_adv_dur_scene_on_event,
    [G5_BLE_SCENE_ADV_RUN] = ble_adv_run_scene_on_event,
    [G5_BLE_SCENE_IBEACON_DUR] = ibeacon_duration_scene_on_event,
    [G5_BLE_SCENE_IBEACON_INPUT] = ibeacon_input_scene_on_event,
    [G5_BLE_SCENE_IBEACON_BCAST] = ibeacon_broadcast_scene_on_event,
    [G5_BLE_SCENE_BADBLE_CONFIG] = badble_config_scene_on_event,
    [G5_BLE_SCENE_BADBLE_FILE] = badble_file_scene_on_event,
    [G5_BLE_SCENE_BADBLE_RUN] = badble_run_scene_on_event,
};

static void (*const kBleSceneOnExit[G5_BLE_SCENE_COUNT])(void*) = {
    [G5_BLE_SCENE_MENU] = ble_menu_scene_on_exit,
    [G5_BLE_SCENE_SCAN] = ble_scan_scene_on_exit,
    [G5_BLE_SCENE_LIST] = ble_list_scene_on_exit,
    [G5_BLE_SCENE_INFO] = ble_info_scene_on_exit,
    [G5_BLE_SCENE_GATT_PROBE] = gatt_probe_scene_on_exit,
    [G5_BLE_SCENE_RAW] = ble_raw_scene_on_exit,
    [G5_BLE_SCENE_ADV_LIB] = ble_adv_lib_scene_on_exit,
    [G5_BLE_SCENE_ADV_DEL] = ble_adv_del_scene_on_exit,
    [G5_BLE_SCENE_ADV_DEL_ASK] = ble_adv_del_ask_scene_on_exit,
    [G5_BLE_SCENE_ADV_HEX] = ble_adv_hex_scene_on_exit,
    [G5_BLE_SCENE_ADV_DUR] = ble_adv_dur_scene_on_exit,
    [G5_BLE_SCENE_ADV_RUN] = ble_adv_run_scene_on_exit,
    [G5_BLE_SCENE_IBEACON_DUR] = ibeacon_duration_scene_on_exit,
    [G5_BLE_SCENE_IBEACON_INPUT] = ibeacon_input_scene_on_exit,
    [G5_BLE_SCENE_IBEACON_BCAST] = ibeacon_broadcast_scene_on_exit,
    [G5_BLE_SCENE_BADBLE_CONFIG] = badble_config_scene_on_exit,
    [G5_BLE_SCENE_BADBLE_FILE] = badble_file_scene_on_exit,
    [G5_BLE_SCENE_BADBLE_RUN] = badble_run_scene_on_exit,
};

static void ble_plugin_on_scene_enter(void* ctx, uint8_t local_scene) {
    if(!ctx || local_scene >= G5_BLE_SCENE_COUNT) return;
    if(kBleSceneOnEnter[local_scene]) kBleSceneOnEnter[local_scene](ctx);
}

static bool ble_plugin_on_scene_event(void* ctx, uint8_t local_scene, SceneManagerEvent event) {
    if(!ctx || local_scene >= G5_BLE_SCENE_COUNT) return false;
    if(kBleSceneOnEvent[local_scene]) return kBleSceneOnEvent[local_scene](ctx, event);
    return false;
}

static void ble_plugin_on_scene_exit(void* ctx, uint8_t local_scene) {
    if(!ctx || local_scene >= G5_BLE_SCENE_COUNT) return;
    if(kBleSceneOnExit[local_scene]) kBleSceneOnExit[local_scene](ctx);
}

/* ── On-demand allocation & 4-step-safe teardown of 4 BLE Canvas Views ────── */
static View* ble_add_canvas_view(
    G5BleCtx* app,
    uint32_t view_id,
    size_t model_sz,
    ViewDrawCallback draw_cb,
    ViewInputCallback input_cb) {
    View* v = view_alloc();
    if(!v) return NULL;
    view_set_context(v, app);
    view_allocate_model(v, ViewModelTypeLocking, model_sz);
    view_set_draw_callback(v, draw_cb);
    view_set_input_callback(v, input_cb);
    view_dispatcher_add_view(app->host->view_dispatcher, view_id, v);
    return v;
}

static void ble_plugin_destroy(void* raw_ctx) {
    G5BleCtx* app = raw_ctx;
    if(!app) return;

    const G5PluginHost* h = app->host;
    if(h) {
        /* Clear any callbacks & .rodata headers registered on host-shared modules before unloading .fal. */
        if(h->submenu) submenu_reset(h->submenu);
        if(h->widget) widget_reset(h->widget);
        if(h->variable_list) {
            if(h->varlist_noop_enter_cb) {
                variable_item_list_set_enter_callback(
                    h->variable_list, h->varlist_noop_enter_cb, NULL);
            }
            variable_item_list_reset(h->variable_list);
        }
        if(h->text_input) text_input_reset(h->text_input);
        if(h->byte_input) {
            byte_input_set_result_callback(h->byte_input, NULL, NULL, NULL, NULL, 0);
            byte_input_set_header_text(h->byte_input, h->empty_str ? h->empty_str : "");
        }

        if(app->ble_list_view) {
            view_dispatcher_remove_view(h->view_dispatcher, h->ble_view_ids[G5_BLE_VIEW_LIST]);
            view_free(app->ble_list_view);
            app->ble_list_view = NULL;
        }
        if(app->ble_info_view) {
            view_dispatcher_remove_view(h->view_dispatcher, h->ble_view_ids[G5_BLE_VIEW_INFO]);
            view_free(app->ble_info_view);
            app->ble_info_view = NULL;
        }
        if(app->gatt_view) {
            view_dispatcher_remove_view(h->view_dispatcher, h->ble_view_ids[G5_BLE_VIEW_GATT]);
            view_free(app->gatt_view);
            app->gatt_view = NULL;
        }
        if(app->ble_raw_view) {
            view_dispatcher_remove_view(h->view_dispatcher, h->ble_view_ids[G5_BLE_VIEW_RAW]);
            view_free(app->ble_raw_view);
            app->ble_raw_view = NULL;
        }
        h->ble_set_live_count(h->app_ctx, 0);
    }

    free(app->bleList);
    app->bleList = NULL;
    app->bleCount = 0;
    bleadv_free_slots(app);

    if(app->data_mutex) {
        furi_mutex_free(app->data_mutex);
        app->data_mutex = NULL;
    }
    free(app);
}

static void* ble_plugin_create(const G5PluginHost* host) {
    if(!host || host->abi_version != G5_PLUGIN_API_VER || !host->view_dispatcher) {
        return NULL;
    }
    G5BleCtx* app = calloc(1, sizeof(G5BleCtx));
    if(!app) return NULL;
    app->host = host;
    app->ibeacon_secs = 30;
    app->last_ble_index = -1;
    app->badble_secs = 30;
    app->bleadv_secs = 30;
    app->bleadv_del = -1;

    app->data_mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    if(!app->data_mutex) {
        ble_plugin_destroy(app);
        return NULL;
    }

    app->ble_list_view = ble_add_canvas_view(
        app,
        host->ble_view_ids[G5_BLE_VIEW_LIST],
        sizeof(BleListModel),
        ble_list_draw_callback,
        ble_list_input_callback);
    app->ble_info_view = ble_add_canvas_view(
        app,
        host->ble_view_ids[G5_BLE_VIEW_INFO],
        sizeof(BleInfoModel),
        ble_info_draw_callback,
        ble_info_input_callback);
    app->gatt_view = ble_add_canvas_view(
        app,
        host->ble_view_ids[G5_BLE_VIEW_GATT],
        sizeof(BleListModel),
        gatt_view_draw_callback,
        gatt_view_input_callback);
    app->ble_raw_view = ble_add_canvas_view(
        app,
        host->ble_view_ids[G5_BLE_VIEW_RAW],
        sizeof(BleListModel),
        ble_raw_view_draw_callback,
        ble_raw_view_input_callback);

    if(!app->ble_list_view || !app->ble_info_view || !app->gatt_view || !app->ble_raw_view) {
        ble_plugin_destroy(app);
        return NULL;
    }
    return app;
}

static const G5PluginVtable kBlePluginVtable = {
    .abi_version = G5_PLUGIN_API_VER,
    .kind = G5_PLUGIN_BLE,
    .create = ble_plugin_create,
    .destroy = ble_plugin_destroy,
    .on_scene_enter = ble_plugin_on_scene_enter,
    .on_scene_event = ble_plugin_on_scene_event,
    .on_scene_exit = ble_plugin_on_scene_exit,
    .on_uart_line = ble_plugin_on_uart_line,
};

static const FlipperAppPluginDescriptor kBlePluginDescriptor = {
    .appid = G5_PLUGIN_APP_ID,
    .ep_api_version = G5_PLUGIN_API_VER,
    .entry_point = &kBlePluginVtable,
};

const FlipperAppPluginDescriptor* g5_ble_plugin_ep(void) {
    return &kBlePluginDescriptor;
}
