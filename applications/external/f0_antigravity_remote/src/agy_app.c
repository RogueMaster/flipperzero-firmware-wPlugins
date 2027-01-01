#include <bt/bt_service/bt.h>
#include <extra_profiles/hid_profile.h>
#include <flipper_format/flipper_format.h>
#include <furi.h>
#include <furi_hal_bt.h>
#include <furi_hal_power.h>
#include <furi_hal_usb.h>
#include <furi_hal_usb_hid.h>
#include <gui/gui.h>
#include <notification/notification_messages.h>
#include <storage/storage.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "telemetry.h"
#include "telemetry_usb.h"

#define SETTINGS_PATH    APP_DATA_PATH("settings.txt")
#define SETTINGS_TYPE    "Antigravity Remote Settings"
#define SETTINGS_VERSION 1
#define BT_KEYS_PATH     APP_DATA_PATH(".bt_hid.keys")
#define BT_NVM_DELAY_MS  200

typedef enum {
    AgyLinkBt,
    AgyLinkUsb,
} AgyLink;

typedef enum {
    AgyScreenMain,
    AgyScreenOptions,
} AgyScreen;

typedef enum {
    AgyOptKeyboard,
    AgyOptVibration,
    AgyOptBacklight,
    AgyOptCOUNT,
} AgyOption;

typedef enum {
    AgyEventInput,
    AgyEventLink,
    AgyEventTelemetry,
    AgyEventClearSent,
} AgyEventKind;

typedef struct {
    AgyEventKind kind;
    union {
        InputEvent input;
        bool connected;
        TelemetryLine telemetry_line;
    };
} AgyEvent;

typedef struct {
    FuriMessageQueue* queue;
    FuriMutex* mutex;
    FuriTimer* sent_timer;

    Gui* gui;
    ViewPort* view_port;
    NotificationApp* notify;
    Bt* bt;
    Storage* storage;
    TelemetryUsb* telemetry_usb;

    FuriHalBleProfileTemplate bt_template;
    FuriHalBleProfileBase* bt_profile;
    FuriHalUsbInterface* prev_usb;

    /* State protected by mutex */
    AgyLink link;
    bool connected;
    AgyScreen screen;
    uint8_t opt_cursor;
    bool kb_us;
    bool vibro_on;
    bool backlight_always;
    char sent_label[16];
    Telemetry telemetry;
} AgyApp;

static BleProfileHidParams agy_bt_params = {
    .mac_xor = 0xA670,
};

static FuriHalUsbHidConfig agy_usb_hid_cfg = {
    .vid = 0x0483,
    .pid = 0x5741,
    .manuf = "Antigravity",
    .product = "Antigravity Remote",
};

static void agy_bt_gap_config(GapConfig* config, FuriHalBleProfileParams params) {
    ble_profile_hid->get_gap_config(config, params);
    strlcpy(config->adv_name + 1, "Antigravity", sizeof(config->adv_name) - 1);
}

static void agy_bt_status_cb(BtStatus status, void* context) {
    FuriMessageQueue* queue = context;
    AgyEvent ev = {.kind = AgyEventLink, .connected = (status == BtStatusConnected)};
    furi_message_queue_put(queue, &ev, 0);
}

static void agy_usb_hid_state_cb(bool connected, void* context) {
    FuriMessageQueue* queue = context;
    AgyEvent ev = {.kind = AgyEventLink, .connected = connected};
    furi_message_queue_put(queue, &ev, 0);
}

static void agy_input_cb(InputEvent* input_event, void* context) {
    FuriMessageQueue* queue = context;
    AgyEvent ev = {.kind = AgyEventInput, .input = *input_event};
    furi_message_queue_put(queue, &ev, 0);
}

static void agy_sent_timer_cb(void* context) {
    FuriMessageQueue* queue = context;
    AgyEvent ev = {.kind = AgyEventClearSent};
    furi_message_queue_put(queue, &ev, 0);
}

/* ---------- Settings Persistence ---------- */

static void agy_settings_load(AgyApp* app) {
    FlipperFormat* ff = flipper_format_file_alloc(app->storage);
    FuriString* hdr = furi_string_alloc();
    uint32_t ver = 0;

    app->kb_us = false; /* DE (QWERTZ) default */
    app->vibro_on = true;
    app->backlight_always = true;

    if(flipper_format_file_open_existing(ff, SETTINGS_PATH) &&
       flipper_format_read_header(ff, hdr, &ver) && furi_string_equal_str(hdr, SETTINGS_TYPE) &&
       ver == SETTINGS_VERSION) {
        flipper_format_read_bool(ff, "KbUs", &app->kb_us, 1);
        flipper_format_read_bool(ff, "Vibro", &app->vibro_on, 1);
        flipper_format_read_bool(ff, "Backlight", &app->backlight_always, 1);
    }

    furi_string_free(hdr);
    flipper_format_file_close(ff);
    flipper_format_free(ff);
}

static void agy_settings_save(AgyApp* app) {
    FlipperFormat* ff = flipper_format_file_alloc(app->storage);
    if(flipper_format_file_open_always(ff, SETTINGS_PATH) &&
       flipper_format_write_header_cstr(ff, SETTINGS_TYPE, SETTINGS_VERSION)) {
        flipper_format_write_bool(ff, "KbUs", &app->kb_us, 1);
        flipper_format_write_bool(ff, "Vibro", &app->vibro_on, 1);
        flipper_format_write_bool(ff, "Backlight", &app->backlight_always, 1);
    }
    flipper_format_file_close(ff);
    flipper_format_free(ff);
}

/* ---------- Link Management (BT HID <-> USB HID) ---------- */

static void agy_link_stop(AgyApp* app) {
    if(app->link == AgyLinkBt && app->bt_profile != NULL) {
        bt_set_status_changed_callback(app->bt, NULL, NULL);
        bt_disconnect(app->bt);
        furi_delay_ms(BT_NVM_DELAY_MS);
        bt_keys_storage_set_default_path(app->bt);
        bt_profile_restore_default(app->bt);
        app->bt_profile = NULL;
    } else if(app->link == AgyLinkUsb) {
        furi_hal_hid_set_state_callback(NULL, NULL);
        if(app->prev_usb != NULL) {
            furi_hal_usb_set_config(app->prev_usb, NULL);
        }
    }
    app->connected = false;
}

static void agy_link_start(AgyApp* app, AgyLink target) {
    app->link = target;
    app->connected = false;

    if(target == AgyLinkBt) {
        app->bt_template = *ble_profile_hid;
        app->bt_template.get_gap_config = agy_bt_gap_config;
        bt_disconnect(app->bt);
        furi_delay_ms(BT_NVM_DELAY_MS);
        bt_keys_storage_set_storage_path(app->bt, BT_KEYS_PATH);
        app->bt_profile = bt_profile_start(app->bt, &app->bt_template, &agy_bt_params);
        furi_check(app->bt_profile);
        furi_hal_bt_start_advertising();
        bt_set_status_changed_callback(app->bt, agy_bt_status_cb, app->queue);
        telemetry_usb_set_enabled(app->telemetry_usb, true);
    } else {
        telemetry_usb_set_enabled(app->telemetry_usb, false);
        app->prev_usb = furi_hal_usb_get_config();
        furi_hal_usb_unlock();
        furi_check(furi_hal_usb_set_config(&usb_hid, &agy_usb_hid_cfg));
        furi_hal_hid_set_state_callback(agy_usb_hid_state_cb, app->queue);
        app->connected = furi_hal_hid_is_connected();
    }
}

/* ---------- HID Key & DE/US Text Sending ---------- */

static void agy_tap_key(AgyApp* app, uint16_t code) {
    if(code == 0) {
        return;
    }
    if(app->link == AgyLinkBt && app->bt_profile != NULL) {
        ble_profile_hid_kb_press(app->bt_profile, code);
        furi_delay_ms(6);
        ble_profile_hid_kb_release(app->bt_profile, code);
        furi_delay_ms(6);
    } else if(app->link == AgyLinkUsb) {
        furi_hal_hid_kb_press(code);
        furi_delay_ms(6);
        furi_hal_hid_kb_release(code);
        furi_delay_ms(6);
    }
}

static uint16_t agy_ascii_to_hid(char c, bool kb_us) {
    if(c >= 'a' && c <= 'z') {
        if(!kb_us) {
            if(c == 'y') {
                return HID_KEYBOARD_Z;
            }
            if(c == 'z') {
                return HID_KEYBOARD_Y;
            }
        }
        return (uint16_t)(HID_KEYBOARD_A + (c - 'a'));
    }
    if(c == '/') {
        return kb_us ? HID_KEYBOARD_SLASH : (KEY_MOD_LEFT_SHIFT | HID_KEYBOARD_7);
    }
    if(c == '-') {
        return kb_us ? HID_KEYBOARD_MINUS : HID_KEYBOARD_SLASH;
    }
    if(c == ' ') {
        return HID_KEYBOARD_SPACEBAR;
    }
    return 0;
}

static void agy_type_slash(AgyApp* app, const char* text) {
    for(const char* p = text; *p != '\0'; p++) {
        agy_tap_key(app, agy_ascii_to_hid(*p, app->kb_us));
    }
    furi_delay_ms(40);
    agy_tap_key(app, HID_KEYBOARD_RETURN);
}

static void agy_apply_backlight(AgyApp* app) {
    if(app->backlight_always) {
        notification_message(app->notify, &sequence_display_backlight_enforce_on);
    } else {
        notification_message(app->notify, &sequence_display_backlight_enforce_auto);
    }
}

static void agy_feedback(AgyApp* app, const char* label) {
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    strlcpy(app->sent_label, label, sizeof(app->sent_label));
    bool vibro = app->vibro_on;
    furi_mutex_release(app->mutex);

    furi_timer_start(app->sent_timer, furi_ms_to_ticks(650));
    if(vibro) {
        notification_message(app->notify, &sequence_single_vibro);
    }
}

/* ---------- Drawing (Pure Canvas Primitives, 128x64) ---------- */

static void agy_draw_bar(Canvas* canvas, int32_t x, int32_t y, int32_t w, int32_t h, int8_t pct) {
    canvas_draw_frame(canvas, x, y, w, h);
    if(pct < 0) {
        return;
    }
    int32_t inner = w - 2;
    int32_t fill = (inner * pct) / 100;
    if(fill > inner) {
        fill = inner;
    }
    if(fill > 0) {
        canvas_draw_box(canvas, x + 1, y + 1, fill, h - 2);
    }
}

static void agy_draw_btn(
    Canvas* canvas,
    int32_t x,
    int32_t y,
    int32_t w,
    int32_t h,
    const char* label,
    bool filled) {
    if(filled) {
        canvas_draw_rbox(canvas, x, y, w, h, 2);
        canvas_set_color(canvas, ColorWhite);
    } else {
        canvas_draw_rframe(canvas, x, y, w, h, 2);
    }
    canvas_draw_str_aligned(canvas, x + w / 2, y + h - 2, AlignCenter, AlignBottom, label);
    if(filled) {
        canvas_set_color(canvas, ColorBlack);
    }
}

static const char* agy_state_badge(const char* s) {
    if(strcmp(s, "working") == 0) {
        return "WORK";
    }
    if(strcmp(s, "tool_use") == 0) {
        return "TOOL";
    }
    if(strcmp(s, "reviewing") == 0) {
        return "REVW";
    }
    if(strcmp(s, "error") == 0) {
        return "ERR!";
    }
    return "IDLE";
}

static void agy_draw_top_bar(Canvas* canvas, const AgyApp* app) {
    canvas_set_font(canvas, FontSecondary);

    /* Link tag on the left */
    const char* link_tag = app->link == AgyLinkBt ? "BT" : "USB";
    if(app->connected) {
        canvas_draw_rbox(canvas, 1, 1, 18, 9, 2);
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_str_aligned(canvas, 10, 8, AlignCenter, AlignBottom, link_tag);
        canvas_set_color(canvas, ColorBlack);
    } else {
        canvas_draw_rframe(canvas, 1, 1, 18, 9, 2);
        canvas_draw_str_aligned(canvas, 10, 8, AlignCenter, AlignBottom, link_tag);
    }

    /* Title / live model / sent flash */
    char title[40];
    if(app->sent_label[0] != '\0') {
        snprintf(title, sizeof(title), "> %s", app->sent_label);
    } else if(app->telemetry.received && app->telemetry.model[0] != '\0') {
        if(app->telemetry.effort[0] != '\0') {
            snprintf(title, sizeof(title), "%s [%s]", app->telemetry.model, app->telemetry.effort);
        } else {
            snprintf(title, sizeof(title), "%s", app->telemetry.model);
        }
    } else {
        snprintf(title, sizeof(title), "Antigravity");
    }
    canvas_draw_str(canvas, 22, 9, title);

    /* Tiny battery indicator on the right */
    uint8_t bat = furi_hal_power_get_pct();
    canvas_draw_frame(canvas, 111, 2, 14, 7);
    canvas_draw_box(canvas, 125, 4, 2, 3);
    int32_t bw = (10 * bat) / 100;
    if(bw > 10) {
        bw = 10;
    }
    if(bw > 0) {
        canvas_draw_box(canvas, 113, 4, bw, 3);
    }

    canvas_draw_line(canvas, 0, 11, 127, 11);
}

static void agy_draw_cb(Canvas* canvas, void* context) {
    AgyApp* app = context;
    furi_mutex_acquire(app->mutex, FuriWaitForever);

    canvas_clear(canvas);
    agy_draw_top_bar(canvas, app);

    if(app->screen == AgyScreenOptions) {
        const char* names[AgyOptCOUNT] = {"Keyboard", "Vibration", "Backlight"};
        const char* vals[AgyOptCOUNT] = {
            app->kb_us ? "US" : "DE",
            app->vibro_on ? "On" : "Off",
            app->backlight_always ? "On" : "Auto",
        };
        for(uint8_t i = 0; i < AgyOptCOUNT; i++) {
            int32_t y = 16 + i * 15;
            if(i == app->opt_cursor) {
                canvas_draw_rbox(canvas, 2, y, 124, 13, 2);
                canvas_set_color(canvas, ColorWhite);
            }
            canvas_draw_str(canvas, 7, y + 10, names[i]);
            canvas_draw_str_aligned(canvas, 121, y + 10, AlignRight, AlignBottom, vals[i]);
            if(i == app->opt_cursor) {
                canvas_set_color(canvas, ColorBlack);
            }
        }
        furi_mutex_release(app->mutex);
        return;
    }

    if(!app->connected) {
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str_aligned(
            canvas,
            64,
            28,
            AlignCenter,
            AlignCenter,
            app->link == AgyLinkBt ? "BT: Antigravity" : "USB HID aktiv");
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str_aligned(canvas, 64, 42, AlignCenter, AlignCenter, "Warte auf PC...");
        canvas_draw_str_aligned(
            canvas, 64, 57, AlignCenter, AlignCenter, "[> halten]: BT/USB  [Back]: Ende");
        furi_mutex_release(app->mutex);
        return;
    }

    /* Live Quota Strip */
    const Telemetry* t = &app->telemetry;
    if(!t->received) {
        const char* msg = telemetry_usb_is_connected(app->telemetry_usb) ?
                              "Warte auf agy-Daten..." :
                              "Start_Bridge.bat starten";
        canvas_draw_str_aligned(canvas, 64, 21, AlignCenter, AlignBottom, msg);
    } else {
        agy_draw_bar(canvas, 2, 14, 62, 7, t->quota_pct);
        char qtxt[24];
        if(t->quota_pct >= 0 && t->reset[0] != '\0') {
            snprintf(qtxt, sizeof(qtxt), "%d%% %s", (int)t->quota_pct, t->reset);
        } else if(t->quota_pct >= 0) {
            snprintf(qtxt, sizeof(qtxt), "%d%%", (int)t->quota_pct);
        } else {
            snprintf(qtxt, sizeof(qtxt), "--%%");
        }
        canvas_draw_str(canvas, 67, 21, qtxt);

        const char* badge = agy_state_badge(t->state);
        uint16_t bw = canvas_string_width(canvas, badge) + 4;
        int32_t bx = 127 - (int32_t)bw;
        canvas_draw_rbox(canvas, bx, 13, bw, 9, 2);
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_str(canvas, bx + 2, 21, badge);
        canvas_set_color(canvas, ColorBlack);
    }
    canvas_draw_line(canvas, 0, 23, 127, 23);

    /* Compact 1-Screen D-Pad */
    agy_draw_btn(canvas, 42, 26, 44, 11, "PLAN", false);
    agy_draw_btn(canvas, 2, 39, 38, 12, "STOP", false);
    agy_draw_btn(canvas, 42, 39, 44, 12, "SEND", true);
    agy_draw_btn(canvas, 88, 39, 38, 12, "ACCEPT", false);
    agy_draw_btn(canvas, 42, 53, 44, 11, "NEW", false);

    canvas_draw_str_aligned(canvas, 2, 34, AlignLeft, AlignBottom, "hold:");
    canvas_draw_str_aligned(canvas, 2, 62, AlignLeft, AlignBottom, "ESC");
    canvas_draw_str_aligned(canvas, 126, 34, AlignRight, AlignBottom, "VOICE");
    canvas_draw_str_aligned(canvas, 126, 62, AlignRight, AlignBottom, "MODEL");

    furi_mutex_release(app->mutex);
}

/* ---------- Input Handling ---------- */

static bool agy_handle_options_input(AgyApp* app, const InputEvent* ev) {
    if(ev->type != InputTypeShort && ev->type != InputTypeRepeat) {
        return true;
    }
    if(ev->key == InputKeyBack) {
        furi_mutex_acquire(app->mutex, FuriWaitForever);
        app->screen = AgyScreenMain;
        furi_mutex_release(app->mutex);
        agy_settings_save(app);
        return true;
    }
    if(ev->key == InputKeyUp) {
        app->opt_cursor = app->opt_cursor > 0 ? app->opt_cursor - 1 : AgyOptCOUNT - 1;
        return true;
    }
    if(ev->key == InputKeyDown) {
        app->opt_cursor = (app->opt_cursor + 1) % AgyOptCOUNT;
        return true;
    }
    if(ev->key == InputKeyLeft || ev->key == InputKeyRight || ev->key == InputKeyOk) {
        furi_mutex_acquire(app->mutex, FuriWaitForever);
        if(app->opt_cursor == AgyOptKeyboard) {
            app->kb_us = !app->kb_us;
        } else if(app->opt_cursor == AgyOptVibration) {
            app->vibro_on = !app->vibro_on;
        } else if(app->opt_cursor == AgyOptBacklight) {
            app->backlight_always = !app->backlight_always;
        }
        furi_mutex_release(app->mutex);
        agy_apply_backlight(app);
        agy_settings_save(app);
    }
    return true;
}

static bool agy_handle_input(AgyApp* app, const InputEvent* ev) {
    if(ev->key == InputKeyBack && ev->type == InputTypeLong) {
        return false; /* exit app */
    }

    if(app->screen == AgyScreenOptions) {
        return agy_handle_options_input(app, ev);
    }

    if(!app->connected) {
        if(ev->key == InputKeyRight && ev->type == InputTypeLong) {
            AgyLink next = (app->link == AgyLinkBt) ? AgyLinkUsb : AgyLinkBt;
            agy_link_stop(app);
            agy_link_start(app, next);
        }
        return true;
    }

    if(ev->key == InputKeyBack && ev->type == InputTypeShort) {
        furi_mutex_acquire(app->mutex, FuriWaitForever);
        app->screen = AgyScreenOptions;
        furi_mutex_release(app->mutex);
        return true;
    }

    if(ev->type != InputTypeShort && ev->type != InputTypeLong) {
        return true;
    }

    bool hold = (ev->type == InputTypeLong);

    switch(ev->key) {
    case InputKeyOk:
        if(hold) {
            agy_tap_key(app, KEY_MOD_LEFT_CTRL | HID_KEYBOARD_M);
            agy_feedback(app, "VOICE");
        } else {
            agy_tap_key(app, HID_KEYBOARD_RETURN);
            agy_feedback(app, "SEND");
        }
        break;
    case InputKeyUp:
        if(hold) {
            agy_type_slash(app, "/compact");
            agy_feedback(app, "/compact");
        } else {
            agy_type_slash(app, "/plan");
            agy_feedback(app, "/plan");
        }
        break;
    case InputKeyDown:
        if(hold) {
            uint16_t slash = app->kb_us ? HID_KEYBOARD_SLASH :
                                          (KEY_MOD_LEFT_SHIFT | HID_KEYBOARD_7);
            agy_tap_key(app, (uint16_t)(KEY_MOD_LEFT_CTRL | slash));
            agy_feedback(app, "MODEL");
        } else {
            agy_tap_key(app, KEY_MOD_LEFT_CTRL | HID_KEYBOARD_N);
            agy_feedback(app, "NEW CHAT");
        }
        break;
    case InputKeyLeft:
        if(hold) {
            agy_tap_key(app, HID_KEYBOARD_ESCAPE);
            agy_feedback(app, "ESC");
        } else {
            agy_tap_key(app, KEY_MOD_LEFT_CTRL | HID_KEYBOARD_D);
            agy_feedback(app, "STOP");
        }
        break;
    case InputKeyRight:
        if(hold) {
            agy_tap_key(app, KEY_MOD_LEFT_ALT | KEY_MOD_LEFT_SHIFT | HID_KEYBOARD_DELETE);
            agy_feedback(app, "REJECT");
        } else {
            agy_tap_key(app, KEY_MOD_LEFT_ALT | HID_KEYBOARD_RETURN);
            agy_feedback(app, "ACCEPT");
        }
        break;
    default:
        break;
    }

    return true;
}

/* ---------- Entry Point ---------- */

int32_t agy_app_main(void* p) {
    UNUSED(p);

    AgyApp* app = malloc(sizeof(AgyApp));
    memset(app, 0, sizeof(*app));
    telemetry_init(&app->telemetry);

    app->queue = furi_message_queue_alloc(16, sizeof(AgyEvent));
    app->mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    app->sent_timer = furi_timer_alloc(agy_sent_timer_cb, FuriTimerTypeOnce, app->queue);

    app->gui = furi_record_open(RECORD_GUI);
    app->notify = furi_record_open(RECORD_NOTIFICATION);
    app->bt = furi_record_open(RECORD_BT);
    app->storage = furi_record_open(RECORD_STORAGE);

    agy_settings_load(app);
    agy_apply_backlight(app);

    /* Dedicated telemetry queue forwarded into main event queue */
    FuriMessageQueue* tel_queue = furi_message_queue_alloc(4, sizeof(TelemetryLine));
    app->telemetry_usb = telemetry_usb_alloc(tel_queue);

    app->view_port = view_port_alloc();
    view_port_draw_callback_set(app->view_port, agy_draw_cb, app);
    view_port_input_callback_set(app->view_port, agy_input_cb, app->queue);
    gui_add_view_port(app->gui, app->view_port, GuiLayerFullscreen);

    agy_link_start(app, AgyLinkBt);

    AgyEvent ev;
    TelemetryLine tline;
    bool running = true;

    while(running) {
        /* Drain any incoming USB CDC telemetry lines */
        while(furi_message_queue_get(tel_queue, &tline, 0) == FuriStatusOk) {
            furi_mutex_acquire(app->mutex, FuriWaitForever);
            char prev_state[TELEMETRY_STATE_SIZE];
            strlcpy(prev_state, app->telemetry.state, sizeof(prev_state));
            bool ok = telemetry_parse_line(&app->telemetry, tline.text);
            bool buzz = ok && app->vibro_on &&
                        telemetry_should_notify(prev_state, app->telemetry.state);
            furi_mutex_release(app->mutex);

            if(buzz) {
                notification_message(app->notify, &sequence_single_vibro);
            }
            if(ok) {
                view_port_update(app->view_port);
            }
        }

        if(furi_message_queue_get(app->queue, &ev, 50) == FuriStatusOk) {
            if(ev.kind == AgyEventInput) {
                running = agy_handle_input(app, &ev.input);
            } else if(ev.kind == AgyEventLink) {
                furi_mutex_acquire(app->mutex, FuriWaitForever);
                app->connected = ev.connected;
                if(!ev.connected && app->screen == AgyScreenOptions) {
                    app->screen = AgyScreenMain;
                }
                furi_mutex_release(app->mutex);
            } else if(ev.kind == AgyEventClearSent) {
                furi_mutex_acquire(app->mutex, FuriWaitForever);
                app->sent_label[0] = '\0';
                furi_mutex_release(app->mutex);
            }
            view_port_update(app->view_port);
        }
    }

    notification_message(app->notify, &sequence_display_backlight_enforce_auto);
    agy_link_stop(app);
    telemetry_usb_free(app->telemetry_usb);
    furi_message_queue_free(tel_queue);

    gui_remove_view_port(app->gui, app->view_port);
    view_port_free(app->view_port);
    furi_timer_free(app->sent_timer);

    furi_record_close(RECORD_STORAGE);
    furi_record_close(RECORD_BT);
    furi_record_close(RECORD_NOTIFICATION);
    furi_record_close(RECORD_GUI);

    furi_mutex_free(app->mutex);
    furi_message_queue_free(app->queue);
    free(app);

    return 0;
}
