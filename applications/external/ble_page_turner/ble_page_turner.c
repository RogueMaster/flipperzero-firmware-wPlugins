// BLE Page Turner for Flipper Zero: the Flipper becomes a standard Bluetooth
// HID keyboard (HOGP) remote, mainly to turn pages on e-readers (Xteink X4
// Pro, Kobo, PocketBook, Android e-readers, ...) with the D-pad. Any host
// that accepts Bluetooth keyboards can pair with it.
//
//   Right / Left   page forward / back (remappable)
//   Up / Down      second action (default volume, remappable)
//   OK             short press: remappable action; hold: another action
//   Back           menu (Remote, Buttons, Forget host); Back again exits
//
// Structure adapted from zuyan9/Flipper-Zero-Kindle-Click (kindle_click.c).

#include <furi.h>
#include <furi_hal.h>
#include <furi_hal_power.h>
#include <stdio.h>
#include <gui/gui.h>
#include <gui/view.h>
#include <gui/view_dispatcher.h>
#include <gui/modules/submenu.h>
#include <gui/modules/variable_item_list.h>
#include <gui/modules/dialog_ex.h>
#include <notification/notification_messages.h>
#include <bt/bt_service/bt.h>
#include <storage/storage.h>

#include "bpt_profile.h"

#define KEYS_PATH    APP_DATA_PATH(".bt_keys")
#define PAIRED_PATH  APP_DATA_PATH("paired")
#define BUTTONS_PATH APP_DATA_PATH("buttons")

// The host drops a press that comes within this of the previous press of the
// same key; releases are never filtered. Keeps press and release in separate
// reports.
#define MIN_PRESS_MS        30
#define HOLD_MS             800
// A page turn pressed while the host is away is delivered once it is ready.
#define PENDING_TTL_MS      30000
// The host drops reports until it has rediscovered GATT and re-opened HID.
// Ready = quiet after the later of its last CCCD write and its last link
// change, else a fallback.
#define READY_QUIET_MS      800
#define READY_FALLBACK_MS   5000
#define BATTERY_PERIOD_MS   60000
#define BATTERY_RENOTIFY_MS (15 * 60 * 1000)
// The GAP advertises every 80-100 ms for 60 s after each start, then every
// 1-2.5 s. Restart before it slows down.
#define ADV_RESTART_MS      55000
#define TICK_MS             20

typedef enum {
    KeyNext, // Page Down
    KeyPrev, // Page Up
    KeyRight,
    KeyLeft,
    KeyVolUp,
    KeyVolDown,
    KeyMediaNext,
    KeyMediaPrev,
    KeyCount,
    KeyNone = KeyCount,
    KeyActionCount,
} KeyId;

typedef enum {
    BtnRight,
    BtnLeft,
    BtnUp,
    BtnDown,
    BtnOk,
    BtnOkHold,
    BtnCount,
} BtnId;

typedef struct {
    bool consumer; // false = keyboard page
    uint16_t usage;
} KeyDef;

// HID usages. Keyboard page (0x07): Page Down 0x4E, Page Up 0x4B,
// Right 0x4F, Left 0x50. Consumer page (0x0C): Volume Increment 0xE9,
// Volume Decrement 0xEA, Scan Next Track 0xB5, Scan Previous Track 0xB6.
static const KeyDef KEYS[KeyCount] = {
    {false, 0x4E}, // KeyNext: page forward
    {false, 0x4B}, // KeyPrev: page backward
    {false, 0x4F}, // KeyRight
    {false, 0x50}, // KeyLeft
    {true, 0x00E9}, // KeyVolUp
    {true, 0x00EA}, // KeyVolDown
    {true, 0x00B5}, // KeyMediaNext
    {true, 0x00B6}, // KeyMediaPrev
};

static const uint8_t DEFAULT_MAP[BtnCount] = {
    [BtnRight] = KeyNext,
    [BtnLeft] = KeyPrev,
    [BtnUp] = KeyNone, // remap in-app (volume/media/arrows) if needed
    [BtnDown] = KeyNone,
    [BtnOk] = KeyNext,
    [BtnOkHold] = KeyNone,
};

static const char* const BTN_LABELS[BtnCount] = {
    [BtnRight] = "Right",
    [BtnLeft] = "Left",
    [BtnUp] = "Up",
    [BtnDown] = "Down",
    [BtnOk] = "OK",
    [BtnOkHold] = "OK hold",
};

static const char* const KEY_NAMES[KeyActionCount] = {
    [KeyNext] = "Next (PgDn)",
    [KeyPrev] = "Prev (PgUp)",
    [KeyRight] = "Arrow Right",
    [KeyLeft] = "Arrow Left",
    [KeyVolUp] = "Vol+",
    [KeyVolDown] = "Vol-",
    [KeyMediaNext] = "Media Next",
    [KeyMediaPrev] = "Media Prev",
    [KeyNone] = "Off",
};

static const char* const KEY_SHORT[KeyActionCount] = {
    [KeyNext] = "Next",
    [KeyPrev] = "Prev",
    [KeyRight] = "Rgt",
    [KeyLeft] = "Lft",
    [KeyVolUp] = "Vol+",
    [KeyVolDown] = "Vol-",
    [KeyMediaNext] = "Med>",
    [KeyMediaPrev] = "Med<",
    [KeyNone] = "Off",
};

typedef enum {
    BptViewRemote,
    BptViewMenu,
    BptViewButtons,
    BptViewForget,
} BptViewId;

typedef enum {
    BptStatusPairing,
    BptStatusWaiting,
    BptStatusConnecting,
    BptStatusReady,
} BptStatus;

typedef struct {
    BptStatus status;
    bool queued;
    uint8_t battery;
    uint8_t held; // buttons held on the Flipper, as 1 << BtnId
    uint8_t ok_r; // center disc fill radius (0..5) while holding OK
    uint8_t map[BtnCount];
} BptModel;

typedef struct {
    Gui* gui;
    ViewDispatcher* view_dispatcher;
    View* remote;
    Submenu* menu;
    VariableItemList* buttons;
    VariableItem* btn_items[BtnCount];
    DialogEx* forget;
    NotificationApp* notifications;
    Storage* storage;
    Bt* bt;
    FuriHalBleProfileBase* profile;
    BptLink* link;

    bool paired;
    uint32_t generation; // last connection seen
    bool connected;
    bool ready; // latched for this connection

    uint8_t map[BtnCount];
    bool down[KeyCount]; // key state the host should see
    uint32_t down_at[KeyCount];
    bool release_wanted[KeyCount];
    bool dirty; // report not yet accepted by the stack

    KeyId pending; // page turn queued until the host is ready
    uint32_t pending_at;
    uint32_t ok_down_at; // OK held: fires BtnOkHold after HOLD_MS
    bool ok_fired;
    uint8_t held; // buttons held on the Flipper, as 1 << BtnId

    uint8_t battery;
    uint32_t battery_read_at;
    bool battery_sent; // notified on this connection
    uint32_t battery_sent_cccd; // link->cccd_at when we notified
    uint32_t battery_sent_at;

    uint32_t adv_since;
    BptModel shown;
} BlePageTurner;

// ---- Link readiness ---------------------------------------------------------
static bool link_ready(BlePageTurner* app) {
    BptLink* link = app->link;
    if(!link->connected || !link->secured) return false;
    if(app->ready) return true;
    uint32_t now = furi_get_tick();
    uint32_t c = link->cccd_at, d = link->link_change_at;
    uint32_t last = !c ? d : !d ? c : (int32_t)(c - d) > 0 ? c : d;
    // Signed: a stamp from the BLE thread can be ahead of now.
    bool quiet = last && !link->fast_interval && (int32_t)(now - last) >= READY_QUIET_MS;
    if(quiet || now - link->secured_at >= READY_FALLBACK_MS) app->ready = true;
    return app->ready;
}

// ---- HID reports ------------------------------------------------------------
// The report carries the full key state, so resending the latest one is
// always correct; a refused report is retried on every tick.
static bool send_report(BlePageTurner* app) {
    uint8_t report[10] = {0}; // modifiers, reserved, 6 keys, consumer usage
    uint8_t n = 2;
    uint16_t usage = 0;
    for(int k = 0; k < KeyCount; k++) {
        if(!app->down[k]) continue;
        if(KEYS[k].consumer)
            usage = KEYS[k].usage; // last one wins
        else if(n < 8)
            report[n++] = (uint8_t)KEYS[k].usage;
    }
    report[8] = usage & 0xFF;
    report[9] = usage >> 8;
    return bpt_profile_send_report(app->profile, report);
}

static void flush_reports(BlePageTurner* app) {
    if(!app->link->connected) {
        app->dirty = false;
        return;
    }
    if(app->dirty && send_report(app)) app->dirty = false;
}

static void key_down(BlePageTurner* app, KeyId k) {
    if(!link_ready(app)) {
        // Like a real remote: reconnect, then deliver the page turn. Only page
        // turns are worth replaying, and only to a host we are paired with.
        if((k == KeyNext || k == KeyPrev) && app->paired) {
            app->pending = k;
            app->pending_at = furi_get_tick();
            notification_message(app->notifications, &sequence_blink_blue_10);
        }
        return;
    }
    if(app->down[k]) { // pressed again before its release went out
        app->release_wanted[k] = false; // keep holding
        return;
    }
    app->down[k] = true;
    app->down_at[k] = furi_get_tick();
    app->release_wanted[k] = false;
    app->dirty = true;
    flush_reports(app);
    notification_message(app->notifications, &sequence_blink_green_10);
}

static void key_up(BlePageTurner* app, KeyId k) {
    if(app->down[k]) app->release_wanted[k] = true; // sent by service_releases()
}

static void service_releases(BlePageTurner* app) {
    for(int k = 0; k < KeyCount; k++) {
        if(app->down[k] && app->release_wanted[k] &&
           furi_get_tick() - app->down_at[k] >= MIN_PRESS_MS) {
            app->down[k] = false;
            app->release_wanted[k] = false;
            app->dirty = true;
        }
    }
    flush_reports(app);
}

static void tap(BlePageTurner* app, KeyId k) {
    key_down(app, k);
    key_up(app, k);
}

static void release_all(BlePageTurner* app) {
    bool any = false;
    for(int k = 0; k < KeyCount; k++) {
        if(app->down[k]) any = true;
        app->down[k] = false;
        app->release_wanted[k] = false;
    }
    app->ok_down_at = 0;
    app->held = 0;
    if(any) {
        app->dirty = true;
        flush_reports(app);
    }
}

static void service_pending(BlePageTurner* app) {
    if(app->pending == KeyNone) return;
    if(furi_get_tick() - app->pending_at > PENDING_TTL_MS) {
        app->pending = KeyNone; // the host didn't come back
        return;
    }
    if(link_ready(app)) {
        KeyId k = app->pending;
        app->pending = KeyNone;
        tap(app, k);
    }
}

static void service_hold(BlePageTurner* app) {
    if(!app->ok_down_at || app->ok_fired) return;
    if(furi_get_tick() - app->ok_down_at < HOLD_MS) return;
    app->ok_fired = true;
    app->held = (app->held & ~(1 << BtnOk)) | (1 << BtnOkHold);
    KeyId k = app->map[BtnOkHold];
    if(k < KeyCount) tap(app, k);
}

static void btn_down(BlePageTurner* app, BtnId btn) {
    KeyId k = app->map[btn];
    if(k < KeyCount) key_down(app, k);
}

static void btn_up(BlePageTurner* app, BtnId btn) {
    KeyId k = app->map[btn];
    if(k >= KeyCount) return;
    for(int b = 0; b < BtnCount; b++) {
        if((app->held & (1 << b)) && app->map[b] == k) return;
    }
    key_up(app, k);
}

// ---- Buttons config ---------------------------------------------------------
static void load_buttons(BlePageTurner* app) {
    memcpy(app->map, DEFAULT_MAP, sizeof(app->map));
    File* file = storage_file_alloc(app->storage);
    if(storage_file_open(file, BUTTONS_PATH, FSAM_READ, FSOM_OPEN_EXISTING)) {
        uint8_t buf[BtnCount];
        if(storage_file_read(file, buf, sizeof(buf)) == sizeof(buf)) {
            bool ok = true;
            for(int b = 0; b < BtnCount; b++) {
                if(buf[b] >= KeyActionCount) ok = false;
            }
            if(ok) memcpy(app->map, buf, sizeof(app->map));
        }
    }
    storage_file_free(file);
}

static void save_buttons(BlePageTurner* app) {
    File* file = storage_file_alloc(app->storage);
    if(storage_file_open(file, BUTTONS_PATH, FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
        storage_file_write(file, app->map, sizeof(app->map));
    }
    storage_file_free(file);
}

static void sync_button_items(BlePageTurner* app) {
    for(int b = 0; b < BtnCount; b++) {
        uint8_t k = app->map[b];
        variable_item_set_current_value_index(app->btn_items[b], k);
        variable_item_set_current_value_text(app->btn_items[b], KEY_NAMES[k]);
    }
}

static void button_change_callback(VariableItem* item) {
    BlePageTurner* app = variable_item_get_context(item);
    for(int b = 0; b < BtnCount; b++) {
        if(app->btn_items[b] == item) {
            uint8_t k = variable_item_get_current_value_index(item);
            app->map[b] = k;
            variable_item_set_current_value_text(item, KEY_NAMES[k]);
            save_buttons(app);
            return;
        }
    }
}

static void buttons_enter_callback(void* context, uint32_t index) {
    BlePageTurner* app = context;
    if(index < BtnCount) {
        app->map[index] = (app->map[index] + 1) % KeyActionCount;
    } else {
        memcpy(app->map, DEFAULT_MAP, sizeof(app->map));
    }
    sync_button_items(app);
    save_buttons(app);
}

// ---- Battery ----------------------------------------------------------------
static void notify_battery(BlePageTurner* app) {
    if(!bpt_profile_set_battery(app->profile, app->battery)) return;
    app->battery_sent = true;
    app->battery_sent_cccd = app->link->cccd_at;
    app->battery_sent_at = furi_get_tick();
}

static void service_battery(BlePageTurner* app) {
    uint32_t now = furi_get_tick();
    if(!app->battery_read_at || now - app->battery_read_at >= BATTERY_PERIOD_MS) {
        app->battery_read_at = now | 1;
        uint8_t pct = furi_hal_power_get_pct();
        bool changed = pct != app->battery;
        app->battery = pct;
        if(changed && link_ready(app)) notify_battery(app);
    }
    if(!link_ready(app)) return;
    // On connecting, once its CCCD writes settle, and now and then.
    uint32_t c = app->link->cccd_at;
    if(!app->battery_sent || (c != app->battery_sent_cccd && (int32_t)(now - c) >= 1000) ||
       now - app->battery_sent_at >= BATTERY_RENOTIFY_MS)
        notify_battery(app);
}

// ---- Link and advertising ---------------------------------------------------
static void set_paired(BlePageTurner* app, bool paired) {
    if(app->paired == paired) return;
    app->paired = paired;
    if(paired) {
        File* file = storage_file_alloc(app->storage);
        storage_file_open(file, PAIRED_PATH, FSAM_WRITE, FSOM_CREATE_ALWAYS);
        storage_file_free(file);
    } else {
        storage_simply_remove(app->storage, PAIRED_PATH);
    }
}

static void service_link(BlePageTurner* app) {
    BptLink* link = app->link;
    uint32_t now = furi_get_tick();
    if(link->generation != app->generation || link->connected != app->connected) {
        app->generation = link->generation;
        app->connected = link->connected;
        app->ready = false;
        app->battery_sent = false;
        app->dirty = false;
        for(int k = 0; k < KeyCount; k++) {
            app->down[k] = false;
            app->release_wanted[k] = false;
        }
        // The GAP restarts fast advertising after a disconnect.
        if(!app->connected) app->adv_since = now;
    }
    // Encrypted: the host used our bond, or just made it.
    if(link->connected && link->secured) set_paired(app, true);

    if(!link->connected && now - app->adv_since >= ADV_RESTART_MS) {
        furi_hal_bt_stop_advertising();
        furi_hal_bt_start_advertising();
        app->adv_since = now;
    }
}

static void forget_host(BlePageTurner* app) {
    app->pending = KeyNone;
    release_all(app);
    furi_delay_ms(100); // let the key-up notification go out
    bt_disconnect(app->bt);
    furi_delay_ms(200); // let the 2nd core update its NVM
    bt_forget_bonded_devices(app->bt);
    furi_hal_bt_start_advertising();
    app->adv_since = furi_get_tick();
    set_paired(app, false);
}

// ---- Views ------------------------------------------------------------------
static void update_view(BlePageTurner* app) {
    uint8_t ok_r = 0;
    if(app->ok_down_at) {
        if(app->ok_fired) {
            ok_r = 5;
        } else {
            uint32_t dt = furi_get_tick() - app->ok_down_at;
            ok_r = dt >= HOLD_MS ? 5 : (1 + (dt * 4) / HOLD_MS);
        }
    } else if(app->held & (1 << BtnOk)) {
        ok_r = 5;
    }
    BptModel now = {
        .status = app->ready           ? BptStatusReady :
                  app->link->connected ? BptStatusConnecting :
                  app->paired          ? BptStatusWaiting :
                                         BptStatusPairing,
        .queued = app->pending != KeyNone,
        .battery = app->battery,
        .held = app->held,
        .ok_r = ok_r,
    };
    memcpy(now.map, app->map, sizeof(now.map));
    if(now.status == app->shown.status && now.queued == app->shown.queued &&
       now.battery == app->shown.battery && now.held == app->shown.held &&
       now.ok_r == app->shown.ok_r && memcmp(now.map, app->shown.map, sizeof(now.map)) == 0)
        return;
    app->shown = now;
    with_view_model(app->remote, BptModel * model, { *model = now; }, true);
}

// Glyph: one byte per row, leftmost pixel in the lowest bit.
static const uint8_t GLYPH_BLUETOOTH[] =
    {0x04, 0x0C, 0x15, 0x0E, 0x04, 0x0E, 0x15, 0x0C, 0x04}; // 5x9

static void draw_battery(Canvas* canvas, int x, int y, uint8_t pct) {
    canvas_draw_frame(canvas, x, y, 11, 7);
    canvas_draw_box(canvas, x + 11, y + 2, 2, 3); // nub
    uint8_t w = pct > 100 ? 100 : pct;
    if(w > 5) canvas_draw_box(canvas, x + 1, y + 1, (9 * w) / 100, 5);
    char buf[5];
    snprintf(buf, sizeof(buf), "%u", pct);
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str(canvas, x + 15, y + 6, buf);
}

static void draw_btn(Canvas* canvas, int cx, int cy, bool held) {
    if(held)
        canvas_draw_disc(canvas, cx, cy, 4);
    else
        canvas_draw_circle(canvas, cx, cy, 4);
}

static void remote_draw(Canvas* canvas, void* model_ptr) {
    BptModel* model = model_ptr;
    canvas_clear(canvas);

    // Left column: title, BT + battery, status, key legend.
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 1, 9, "BLE Page Turner");

    bool linked = model->status >= BptStatusConnecting;
    if(linked)
        canvas_draw_rbox(canvas, 1, 13, 9, 11, 2);
    else
        canvas_draw_rframe(canvas, 1, 13, 9, 11, 2);
    canvas_set_color(canvas, linked ? ColorWhite : ColorBlack);
    canvas_draw_xbm(canvas, 3, 14, 5, 9, GLYPH_BLUETOOTH);
    canvas_set_color(canvas, ColorBlack);

    draw_battery(canvas, 12, 13, model->battery);

    canvas_set_font(canvas, FontPrimary);
    if(model->status == BptStatusReady) {
        canvas_draw_str(canvas, 1, 38, "Connected");
    } else if(model->status == BptStatusConnecting) {
        canvas_draw_str(canvas, 1, 38, "Connecting");
    } else if(model->status == BptStatusWaiting) {
        canvas_draw_str(canvas, 1, 38, "Waiting");
        canvas_set_font(canvas, FontSecondary);
        if(!model->queued) canvas_draw_str(canvas, 2, 47, "for host");
    } else {
        canvas_draw_str(canvas, 1, 38, "Not paired");
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str(canvas, 1, 47, "Pair on host");
    }
    if(model->queued) {
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str(canvas, 1, 47, "Turn queued");
    }

    canvas_set_font(canvas, FontSecondary);
    char buf[32];
    snprintf(
        buf,
        sizeof(buf),
        "R:%s L:%s",
        KEY_SHORT[model->map[BtnRight]],
        KEY_SHORT[model->map[BtnLeft]]);
    canvas_draw_str(canvas, 1, 56, buf);
    snprintf(
        buf,
        sizeof(buf),
        "U:%s D:%s OK:%s",
        KEY_SHORT[model->map[BtnUp]],
        KEY_SHORT[model->map[BtnDown]],
        KEY_SHORT[model->map[BtnOk]]);
    canvas_draw_str(canvas, 1, 63, buf);

    // Right side: simple D-pad, center (99, 34), arms 14 px.
    const int cx = 99, cy = 34;
    canvas_draw_circle(canvas, cx, cy, 17);
    draw_btn(canvas, cx, cy - 14, model->held & (1 << BtnUp));
    draw_btn(canvas, cx, cy + 14, model->held & (1 << BtnDown));
    draw_btn(canvas, cx - 14, cy, model->held & (1 << BtnLeft));
    draw_btn(canvas, cx + 14, cy, model->held & (1 << BtnRight));
    if(model->ok_r)
        canvas_draw_disc(canvas, cx, cy, model->ok_r);
    else
        canvas_draw_circle(canvas, cx, cy, 4);
}

static bool remote_input(InputEvent* event, void* context) {
    BlePageTurner* app = context;
    BtnId btn;
    switch(event->key) {
    case InputKeyRight:
        btn = BtnRight;
        break;
    case InputKeyLeft:
        btn = BtnLeft;
        break;
    case InputKeyUp:
        btn = BtnUp;
        break;
    case InputKeyDown:
        btn = BtnDown;
        break;
    case InputKeyOk:
        btn = BtnOk;
        break;
    default:
        return false; // Back: to the menu
    }
    if(event->type == InputTypePress) {
        if(btn == BtnOk && app->map[BtnOkHold] != KeyNone) {
            app->held |= 1 << BtnOk;
            app->ok_down_at = furi_get_tick() | 1;
            app->ok_fired = false;
        } else {
            app->held |= 1 << btn;
            btn_down(app, btn);
        }
    } else if(event->type == InputTypeRelease) {
        if(btn == BtnOk && app->map[BtnOkHold] != KeyNone) {
            app->held &= ~((1 << BtnOk) | (1 << BtnOkHold));
            app->ok_down_at = 0;
            if(!app->ok_fired) {
                btn_down(app, BtnOk);
                btn_up(app, BtnOk);
            } else {
                btn_up(app, BtnOkHold);
            }
        } else {
            app->held &= ~(1 << btn);
            btn_up(app, btn);
        }
    }
    update_view(app);
    return true;
}

static void remote_exit(void* context) {
    release_all(context);
}

static uint32_t to_menu(void* context) {
    UNUSED(context);
    return BptViewMenu;
}

static uint32_t to_exit(void* context) {
    UNUSED(context);
    return VIEW_NONE;
}

static void menu_callback(void* context, uint32_t index) {
    BlePageTurner* app = context;
    view_dispatcher_switch_to_view(app->view_dispatcher, index);
}

static void forget_callback(DialogExResult result, void* context) {
    BlePageTurner* app = context;
    if(result == DialogExResultRight) {
        forget_host(app);
        view_dispatcher_switch_to_view(app->view_dispatcher, BptViewRemote);
    } else if(result == DialogExResultLeft) {
        view_dispatcher_switch_to_view(app->view_dispatcher, BptViewMenu);
    }
}

static void tick(void* context) {
    BlePageTurner* app = context;
    service_link(app);
    service_pending(app);
    service_releases(app);
    service_hold(app);
    service_battery(app);
    link_ready(app); // latches readiness for the status line
    update_view(app);
}

// ---- App --------------------------------------------------------------------
int32_t ble_page_turner_app(void* p) {
    UNUSED(p);
    BlePageTurner* app = malloc(sizeof(BlePageTurner));
    memset(app, 0, sizeof(BlePageTurner));
    app->pending = KeyNone;
    app->shown.battery = 0xFF; // draw on the first tick

    app->gui = furi_record_open(RECORD_GUI);
    app->notifications = furi_record_open(RECORD_NOTIFICATION);
    app->storage = furi_record_open(RECORD_STORAGE);
    app->bt = furi_record_open(RECORD_BT);
    app->paired = storage_file_exists(app->storage, PAIRED_PATH);
    load_buttons(app);

    app->view_dispatcher = view_dispatcher_alloc();
    view_dispatcher_set_event_callback_context(app->view_dispatcher, app);
    view_dispatcher_set_tick_event_callback(app->view_dispatcher, tick, TICK_MS);
    view_dispatcher_attach_to_gui(app->view_dispatcher, app->gui, ViewDispatcherTypeFullscreen);

    app->remote = view_alloc();
    view_set_context(app->remote, app);
    view_allocate_model(app->remote, ViewModelTypeLocking, sizeof(BptModel));
    view_set_draw_callback(app->remote, remote_draw);
    view_set_input_callback(app->remote, remote_input);
    view_set_exit_callback(app->remote, remote_exit);
    view_set_previous_callback(app->remote, to_menu);
    view_dispatcher_add_view(app->view_dispatcher, BptViewRemote, app->remote);

    app->menu = submenu_alloc();
    submenu_set_header(app->menu, "BLE Page Turner");
    submenu_add_item(app->menu, "Remote", BptViewRemote, menu_callback, app);
    submenu_add_item(app->menu, "Buttons", BptViewButtons, menu_callback, app);
    submenu_add_item(app->menu, "Forget host", BptViewForget, menu_callback, app);
    view_set_previous_callback(submenu_get_view(app->menu), to_exit);
    view_dispatcher_add_view(app->view_dispatcher, BptViewMenu, submenu_get_view(app->menu));

    app->buttons = variable_item_list_alloc();
    for(int b = 0; b < BtnCount; b++) {
        app->btn_items[b] = variable_item_list_add(
            app->buttons, BTN_LABELS[b], KeyActionCount, button_change_callback, app);
    }
    variable_item_list_add(app->buttons, "Reset defaults", 1, NULL, app);
    variable_item_list_set_enter_callback(app->buttons, buttons_enter_callback, app);
    sync_button_items(app);
    view_set_previous_callback(variable_item_list_get_view(app->buttons), to_menu);
    view_dispatcher_add_view(
        app->view_dispatcher, BptViewButtons, variable_item_list_get_view(app->buttons));

    app->forget = dialog_ex_alloc();
    dialog_ex_set_header(app->forget, "Forget the host?", 64, 2, AlignCenter, AlignTop);
    dialog_ex_set_text(
        app->forget,
        "Then forget the Flipper on\nthe host too (Bluetooth\ndevices), and pair again.",
        64,
        33,
        AlignCenter,
        AlignCenter);
    dialog_ex_set_left_button_text(app->forget, "Cancel");
    dialog_ex_set_right_button_text(app->forget, "Forget");
    dialog_ex_set_result_callback(app->forget, forget_callback);
    dialog_ex_set_context(app->forget, app);
    view_set_previous_callback(dialog_ex_get_view(app->forget), to_menu);
    view_dispatcher_add_view(app->view_dispatcher, BptViewForget, dialog_ex_get_view(app->forget));

    // Keep the Flipper awake while the remote is active: if it sleeps, BLE
    // advertising stops and the host can't see us.
    furi_hal_power_insomnia_enter();

    // Take over Bluetooth, as the Flipper's own Remote app does.
    bt_disconnect(app->bt);
    furi_delay_ms(200); // let the 2nd core update its NVM
    bt_keys_storage_set_storage_path(app->bt, KEYS_PATH);
    app->profile = bt_profile_start(app->bt, bpt_profile, NULL);
    furi_check(app->profile);
    app->link = bpt_profile_link(app->profile);
    app->battery = furi_hal_power_get_pct();
    bpt_profile_set_battery(app->profile, app->battery);
    furi_hal_bt_start_advertising();
    app->adv_since = furi_get_tick();

    view_dispatcher_switch_to_view(app->view_dispatcher, BptViewRemote);
    view_dispatcher_run(app->view_dispatcher);

    release_all(app);
    furi_delay_ms(100); // let the key-up notification go out
    furi_hal_power_insomnia_exit();
    bt_disconnect(app->bt);
    furi_delay_ms(200);
    bt_keys_storage_set_default_path(app->bt);
    furi_check(bt_profile_restore_default(app->bt));

    view_dispatcher_remove_view(app->view_dispatcher, BptViewRemote);
    view_dispatcher_remove_view(app->view_dispatcher, BptViewMenu);
    view_dispatcher_remove_view(app->view_dispatcher, BptViewButtons);
    view_dispatcher_remove_view(app->view_dispatcher, BptViewForget);
    view_free(app->remote);
    submenu_free(app->menu);
    variable_item_list_free(app->buttons);
    dialog_ex_free(app->forget);
    view_dispatcher_free(app->view_dispatcher);

    furi_record_close(RECORD_BT);
    furi_record_close(RECORD_STORAGE);
    furi_record_close(RECORD_NOTIFICATION);
    furi_record_close(RECORD_GUI);
    free(app);
    return 0;
}
