/*
 * wmbuster — wM-Buster for Flipper Zero.
 *
 * GUI thread runs the ViewDispatcher; a single worker thread drains the
 * CC1101 RX FIFO, decodes 3-of-6 / NRZ / Manchester, verifies CRC, and
 * hands frames to wmbus_app_on_telegram(). All meter-table mutations are
 * guarded by app->lock; the GUI re-reads on a 500 ms tick.
 */

#include "wmbus_app_i.h"
#include "../radio/wmbus_worker.h"
#include "key_store.h"
#include "driver_packs.h"
#include "telegram.h"
#include "meters_db.h"
#include "meter_kinds.h"
#include "logger.h"
#include "history_log.h"
#include "../ui/scan_canvas.h"
#include "../ui/detail_canvas.h"
#include "../ui/about_canvas.h"

#include <furi_hal_light.h>
#include <furi_hal_rtc.h>
#include <furi_hal_resources.h>

#include "../protocol/wmbus_link.h"
#include "../protocol/wmbus_compact.h"
#include "../protocol/wmbus_manuf.h"
#include "../protocol/wmbus_medium.h"
#include "meter_type.h"

#include <furi.h>
#include <gui/gui.h>
#include <string.h>

/* Forward decls from views directory. */
void wmbus_view_meters_enter(void*);
bool wmbus_view_meters_event(void*, SceneManagerEvent);
void wmbus_view_meters_exit(void*);
void wmbus_view_detail_enter(void*);
bool wmbus_view_detail_event(void*, SceneManagerEvent);
void wmbus_view_detail_exit(void*);
void wmbus_view_settings_enter(void*);
bool wmbus_view_settings_event(void*, SceneManagerEvent);
void wmbus_view_settings_exit(void*);
void wmbus_view_keys_enter(void*);
bool wmbus_view_keys_event(void*, SceneManagerEvent);
void wmbus_view_keys_exit(void*);
void wmbus_view_key_entry_enter(void*);
bool wmbus_view_key_entry_event(void*, SceneManagerEvent);
void wmbus_view_key_entry_exit(void*);

/* GUI tick: refreshes the meter list, or the detail header and RSSI
 * sparkline, when new telegrams have arrived (the detail screen on every
 * tick, for its countdown). Pull-based to avoid
 * dispatcher-queue contention from the worker. Also writes SD log lines that
 * have waited long enough and the day's telegrams for the history, on every
 * screen. */
extern void wmbus_view_meters_refresh(WmbusApp* app);
extern void wmbus_view_detail_refresh(WmbusApp* app);
extern void wmbus_view_meters_log_changed(WmbusApp* app);
extern void wmbus_view_settings_log_changed(WmbusApp* app);
static void on_tick_event(void* ctx) {
    WmbusApp* app = ctx;
    wmbus_log_tick();
    history_log_tick(app);
    if(wmbus_log_problem() != app->shown_log_problem) {
        if(app->on_meters_view)
            wmbus_view_meters_log_changed(app);
        else if(app->rare_view == WmbusViewSettings)
            wmbus_view_settings_log_changed(app);
    }
    if(!app->on_meters_view && !app->on_detail_view) return;
    /* The detail screen refreshes on every tick: the finder countdown and
     * the Info page's "late" move on without a packet. */
    if(app->on_detail_view) {
        app->last_shown_seq = app->telegram_seq;
        wmbus_view_detail_refresh(app);
        return;
    }
    if(app->telegram_seq == app->last_shown_seq) return;
    app->last_shown_seq = app->telegram_seq;
    if(app->on_meters_view)
        wmbus_view_meters_refresh(app);
    else
        wmbus_view_detail_refresh(app);
}

/* ------------- About scene ------------- */
static void about_enter(void* ctx) {
    WmbusApp* app = ctx;
    if(!wmbus_heap_has(WMBUS_RARE_VIEW_HEAP)) {
        wmbus_no_memory_show(app);
        return;
    }
    wmbus_rare_view_open(app, WmbusViewAbout);
    view_dispatcher_switch_to_view(app->view_dispatcher, WmbusViewAbout);
}
static bool about_event(void* ctx, SceneManagerEvent e) {
    return wmbus_no_memory_event(ctx, e);
}
static void about_exit(void* ctx) {
    wmbus_no_memory_hide(ctx);
}

/* ------------- Result popup (Export, Clear meters) ------------- *
 * Closes itself after 2 s, or on Back. */
enum {
    MenuEventPopupDone = 1,
    MenuEventClear,
    MenuEventCancel
};

/* The popup keeps the pointer, so its text has to outlive the call. */
static char s_popup_text[96];

static void result_popup_done(void* ctx) {
    WmbusApp* app = ctx;
    view_dispatcher_send_custom_event(app->view_dispatcher, MenuEventPopupDone);
}

static void vibrate_once(WmbusApp* app) {
    if(app->settings.vibration) notification_message(app->notifications, &sequence_single_vibro);
}

/* Title over s_popup_text, or the title alone when that is empty. */
static void result_popup_show(WmbusApp* app, const char* title) {
    bool has_text = s_popup_text[0] != 0;
    popup_reset(app->popup);
    popup_set_header(app->popup, title, 64, has_text ? 12 : 32, AlignCenter, AlignCenter);
    if(has_text) popup_set_text(app->popup, s_popup_text, 64, 38, AlignCenter, AlignCenter);
    popup_set_context(app->popup, app);
    popup_set_callback(app->popup, result_popup_done);
    popup_set_timeout(app->popup, 2000);
    popup_enable_timeout(app->popup);
    view_dispatcher_switch_to_view(app->view_dispatcher, WmbusViewPopup);
}

/* ------------- Screens created when opened ------------- */

/* Left free after creating the worker or a screen: the firmware's malloc
 * reboots the Flipper when it finds nothing. */
#define OPEN_HEAP_MARGIN 1536

bool wmbus_heap_has_split(size_t need, size_t block) {
    return memmgr_get_free_heap() >= need + OPEN_HEAP_MARGIN &&
           memmgr_heap_get_max_free_block() >= block;
}

/* All of `need` fits the largest block, so it fits however it is split. */
bool wmbus_heap_has(size_t need) {
    return wmbus_heap_has_split(need, need);
}

bool wmbus_heap_make_room(WmbusApp* app, size_t need) {
    if(wmbus_heap_has(need)) return true;
    if(!app->worker) return false;
    wmbus_scanning_stop(app);
    return wmbus_heap_has(need);
}

/* The larger of the two models: Scan and Detail share one block. */
static size_t meter_model_size(void) {
    return MAX(scan_canvas_model_size(), detail_canvas_model_size());
}

static size_t meter_views_heap(void) {
    return scan_canvas_heap() + detail_canvas_heap() + meter_model_size() + 8;
}

bool wmbus_scan_view_open(WmbusApp* app) {
    if(app->scan_canvas && !app->detail_has_model) return true;
    if(!app->scan_canvas) {
        if(!wmbus_heap_has(meter_views_heap())) return false;
        app->meter_model = malloc(meter_model_size());
        app->scan_canvas = scan_canvas_alloc();
        app->detail_canvas = detail_canvas_alloc();
        view_dispatcher_add_view(
            app->view_dispatcher, WmbusViewScan, scan_canvas_get_view(app->scan_canvas));
        view_dispatcher_add_view(
            app->view_dispatcher,
            WmbusViewDetailCanvas,
            detail_canvas_get_view(app->detail_canvas));
    }
    detail_canvas_set_model(app->detail_canvas, NULL);
    scan_canvas_set_model(app->scan_canvas, app->meter_model);
    scan_canvas_set_position(app->scan_canvas, app->scan_position);
    app->detail_has_model = false;
    return true;
}

void wmbus_detail_view_open(WmbusApp* app) {
    if(app->detail_has_model) return;
    app->scan_position = scan_canvas_get_position(app->scan_canvas);
    scan_canvas_set_model(app->scan_canvas, NULL);
    detail_canvas_set_model(app->detail_canvas, app->meter_model);
    app->detail_has_model = true;
}

void wmbus_meter_views_close(WmbusApp* app) {
    if(!app->scan_canvas) return;
    if(!app->detail_has_model) app->scan_position = scan_canvas_get_position(app->scan_canvas);
    view_dispatcher_remove_view(app->view_dispatcher, WmbusViewScan);
    view_dispatcher_remove_view(app->view_dispatcher, WmbusViewDetailCanvas);
    scan_canvas_free(app->scan_canvas);
    detail_canvas_free(app->detail_canvas);
    free(app->meter_model);
    app->scan_canvas = NULL;
    app->detail_canvas = NULL;
    app->detail_has_model = false;
}

void wmbus_rare_view_open(WmbusApp* app, WmbusView id) {
    View* view;
    if(id == WmbusViewSettings) {
        app->var_list = variable_item_list_alloc();
        view = variable_item_list_get_view(app->var_list);
    } else if(id == WmbusViewDetail) {
        app->text_box = text_box_alloc();
        view = text_box_get_view(app->text_box);
    } else if(id == WmbusViewByteInput) {
        app->byte_input = byte_input_alloc();
        view = byte_input_get_view(app->byte_input);
    } else {
        app->about_canvas = about_canvas_alloc();
        view = about_canvas_get_view(app->about_canvas);
    }
    app->rare_view = id;
    view_dispatcher_add_view(app->view_dispatcher, id, view);
}

void wmbus_rare_view_close(WmbusApp* app) {
    const WmbusView id = app->rare_view;
    if(id == WmbusViewNone) return;
    app->rare_view = WmbusViewNone;
    view_dispatcher_remove_view(app->view_dispatcher, id);
    if(id == WmbusViewSettings)
        variable_item_list_free(app->var_list);
    else if(id == WmbusViewDetail)
        text_box_free(app->text_box);
    else if(id == WmbusViewByteInput)
        byte_input_free(app->byte_input);
    else
        about_canvas_free(app->about_canvas);
}

/* Also called on the worker thread, by meters_db_spare. A pointer that is
 * just being set or cleared only makes it set aside too much for a moment. */
size_t wmbus_app_pending_heap(const WmbusApp* app) {
    return (app->worker ? 0 : wmbus_worker_heap()) + (app->scan_canvas ? 0 : meter_views_heap());
}

static const char k_no_memory[] = "Not enough memory";
static const char k_no_memory_hint[] = "Close USB apps\nor clear meters";

void wmbus_no_memory_show(WmbusApp* app) {
    app->no_memory = true;
    snprintf(s_popup_text, sizeof(s_popup_text), "%s", k_no_memory_hint);
    result_popup_show(app, k_no_memory);
}

bool wmbus_no_memory_event(WmbusApp* app, SceneManagerEvent e) {
    if(!app->no_memory || e.type != SceneManagerEventTypeCustom || e.event != MenuEventPopupDone)
        return false;
    scene_manager_previous_scene(app->scene_manager);
    return true;
}

void wmbus_no_memory_hide(WmbusApp* app) {
    if(!app->no_memory) return;
    app->no_memory = false;
    popup_reset(app->popup);
}

/* ------------- Export scene ------------- *
 * Writes the meter table to export/meters_<date>_<time>.csv and says how
 * it went. */
static void export_enter(void* ctx) {
    WmbusApp* app = ctx;
    static char name[40];
    furi_mutex_acquire(app->lock, FuriWaitForever);
    size_t count = app->meters.count;
    furi_mutex_release(app->lock);

    const char* title;
    if(count == 0) {
        title = "No meters";
        snprintf(s_popup_text, sizeof(s_popup_text), "Nothing to export yet");
    } else if(!wmbus_heap_make_room(app, wmbus_meters_export_heap())) {
        title = k_no_memory;
        snprintf(s_popup_text, sizeof(s_popup_text), "%s", k_no_memory_hint);
    } else {
        int no_driver = 0;
        int n = wmbus_meters_export(app, name, sizeof(name), &no_driver);
        if(n < 0) {
            title = "SD card error";
            snprintf(s_popup_text, sizeof(s_popup_text), "Export failed");
        } else if(no_driver) {
            title = "Exported";
            snprintf(
                s_popup_text,
                sizeof(s_popup_text),
                "%d meter%s, %d without\nreading: no driver",
                n,
                n == 1 ? "" : "s",
                no_driver);
        } else {
            title = "Exported";
            snprintf(
                s_popup_text,
                sizeof(s_popup_text),
                "%d meter%s to\nexport/%s",
                n,
                n == 1 ? "" : "s",
                name);
        }
    }
    result_popup_show(app, title);
}

static bool export_event(void* ctx, SceneManagerEvent e) {
    WmbusApp* app = ctx;
    if(e.type == SceneManagerEventTypeCustom && e.event == MenuEventPopupDone) {
        scene_manager_previous_scene(app->scene_manager);
        return true;
    }
    return false;
}

static void export_exit(void* ctx) {
    WmbusApp* app = ctx;
    popup_reset(app->popup);
}

/* ------------- Clear meters scene ------------- *
 * Asks first, as it can't be undone, then says how many meters went. An
 * empty list goes straight to the result. */

/* What the dialog takes: the view, its model and mutex, and its strings.
 * Measured: 496 bytes. */
#define CLEAR_DIALOG_HEAP 512

/* Called from the dialog's own input handler: the scene event does the
 * work, as it frees the dialog. */
static void clear_dialog_result(DialogExResult result, void* ctx) {
    WmbusApp* app = ctx;
    if(result == DialogExResultRight)
        view_dispatcher_send_custom_event(app->view_dispatcher, MenuEventClear);
    else if(result == DialogExResultLeft)
        view_dispatcher_send_custom_event(app->view_dispatcher, MenuEventCancel);
}

/* The dialog exists only while it is needed, to save heap. Call this once
 * another view is on screen: removing the current one stops the dispatcher,
 * which closes the app. */
static void clear_dialog_free(WmbusApp* app) {
    if(!app->clear_dialog) return;
    view_dispatcher_remove_view(app->view_dispatcher, WmbusViewClearDialog);
    dialog_ex_free(app->clear_dialog);
    app->clear_dialog = NULL;
}

/* Drop every meter from the table and meters.csv, also those that are only
 * in the file because the heap was short. Pins (favourites.csv)
 * stay, so a pinned meter is pinned again when it is next heard. The water history
 * goes too, also of meters that are not listed. */
static void clear_meters(WmbusApp* app) {
    /* The radio may still run from Scan and would refill the list at once;
     * Scan starts it again. */
    wmbus_scanning_stop(app);
    size_t saved_only = 0;
    bool counted = wmbus_meters_saved_only(app, &app->meters, &saved_only);
    furi_mutex_acquire(app->lock, FuriWaitForever);
    size_t count = app->meters.count + saved_only;
    meter_table_clear(&app->meters);
    app->selected = -1;
    furi_mutex_release(app->lock);

    const bool history_gone = history_log_clear(app);

    const char* title = "Cleared";
    if(counted)
        snprintf(
            s_popup_text,
            sizeof(s_popup_text),
            "%u meter%s",
            (unsigned)count,
            count == 1 ? "" : "s");
    else
        snprintf(s_popup_text, sizeof(s_popup_text), "All meters");
    if(!wmbus_meters_clear(app->storage)) {
        title = "SD card error";
        snprintf(s_popup_text, sizeof(s_popup_text), "Saved list not deleted");
    } else if(!history_gone) {
        title = "SD card error";
        snprintf(s_popup_text, sizeof(s_popup_text), "History not deleted");
    }
    result_popup_show(app, title);
    vibrate_once(app);
}

static void clear_enter(void* ctx) {
    WmbusApp* app = ctx;
    furi_mutex_acquire(app->lock, FuriWaitForever);
    size_t count = app->meters.count;
    furi_mutex_release(app->lock);
    static const MeterTable k_empty = {0};
    size_t saved_only = 0;
    /* Not counted for lack of memory: there may be some, so ask. */
    if(count == 0 && !history_log_exists(app) &&
       wmbus_meters_saved_only(app, &k_empty, &saved_only) && saved_only == 0) {
        /* Nothing is deleted here: a meter heard since the count was read
         * must not go without the question. */
        s_popup_text[0] = 0;
        result_popup_show(app, "No meters");
        vibrate_once(app);
        return;
    }
    if(!wmbus_heap_make_room(app, CLEAR_DIALOG_HEAP)) {
        snprintf(s_popup_text, sizeof(s_popup_text), "Close USB apps\nand try again");
        result_popup_show(app, k_no_memory);
        return;
    }
    DialogEx* d = app->clear_dialog = dialog_ex_alloc();
    dialog_ex_set_header(d, "Clear meters?", 64, 12, AlignCenter, AlignCenter);
    dialog_ex_set_text(
        d,
        "The list and the water\nhistory will be deleted.\nPins stay.",
        64,
        32,
        AlignCenter,
        AlignCenter);
    dialog_ex_set_left_button_text(d, "Cancel");
    dialog_ex_set_right_button_text(d, "Clear");
    dialog_ex_set_context(d, app);
    dialog_ex_set_result_callback(d, clear_dialog_result);
    view_dispatcher_add_view(app->view_dispatcher, WmbusViewClearDialog, dialog_ex_get_view(d));
    view_dispatcher_switch_to_view(app->view_dispatcher, WmbusViewClearDialog);
}

static bool clear_event(void* ctx, SceneManagerEvent e) {
    WmbusApp* app = ctx;
    if(e.type != SceneManagerEventTypeCustom) return false;
    if(e.event == MenuEventClear) {
        /* A second press queued before the first was handled finds no dialog. */
        if(app->clear_dialog) {
            clear_meters(app);
            clear_dialog_free(app);
        }
        return true;
    }
    if(e.event == MenuEventCancel || e.event == MenuEventPopupDone) {
        scene_manager_previous_scene(app->scene_manager);
        return true;
    }
    return false;
}

/* The dialog, if Cancel or Back closed it, is freed by start_enter. */
static void clear_exit(void* ctx) {
    WmbusApp* app = ctx;
    popup_reset(app->popup);
}

/* ------------- Start (root menu) scene ------------- */
enum {
    StartIdxScan = 0,
    StartIdxKeys,
    StartIdxExport,
    StartIdxClear,
    StartIdxAbout
};

static void start_pick(void* ctx, uint32_t idx) {
    WmbusApp* app = ctx;
    if(idx == StartIdxScan)
        scene_manager_next_scene(app->scene_manager, WmbusSceneMeters);
    else if(idx == StartIdxKeys)
        scene_manager_next_scene(app->scene_manager, WmbusSceneKeys);
    else if(idx == StartIdxExport)
        scene_manager_next_scene(app->scene_manager, WmbusSceneExport);
    else if(idx == StartIdxClear)
        scene_manager_next_scene(app->scene_manager, WmbusSceneClear);
    else if(idx == StartIdxAbout)
        scene_manager_next_scene(app->scene_manager, WmbusSceneAbout);
}

static void start_enter(void* ctx) {
    WmbusApp* app = ctx;
    /* Keep the worker alive across navigation; only the LED and the alert
     * are gated by scene, so they tell whether scanning is on screen. */
    wmbus_scanning_indicator_off(app);
    submenu_reset(app->submenu);
    /* No Settings here: Scan opens them with Left (Config). */
    submenu_add_item(app->submenu, "Scan", StartIdxScan, start_pick, app);
    submenu_add_item(app->submenu, "Keys", StartIdxKeys, start_pick, app);
    submenu_add_item(app->submenu, "Export CSV", StartIdxExport, start_pick, app);
    submenu_add_item(app->submenu, "Clear meters", StartIdxClear, start_pick, app);
    submenu_add_item(app->submenu, "About", StartIdxAbout, start_pick, app);
    view_dispatcher_switch_to_view(app->view_dispatcher, WmbusViewSubmenu);
    clear_dialog_free(app);
    wmbus_rare_view_close(app);
    wmbus_meter_views_close(app);
}

static bool start_event(void* ctx, SceneManagerEvent e) {
    (void)ctx;
    (void)e;
    return false;
}
static void start_exit(void* ctx) {
    WmbusApp* app = ctx;
    submenu_reset(app->submenu);
}

/* ------------- Scene table ------------- */
static void (*const k_on_enter[])(void*) = {
    [WmbusSceneStart] = start_enter,
    [WmbusSceneMeters] = wmbus_view_meters_enter,
    [WmbusSceneDetail] = wmbus_view_detail_enter,
    [WmbusSceneSettings] = wmbus_view_settings_enter,
    [WmbusSceneAbout] = about_enter,
    [WmbusSceneKeys] = wmbus_view_keys_enter,
    [WmbusSceneExport] = export_enter,
    [WmbusSceneClear] = clear_enter,
    [WmbusSceneKeyEntry] = wmbus_view_key_entry_enter,
};
static bool (*const k_on_event[])(void*, SceneManagerEvent) = {
    [WmbusSceneStart] = start_event,
    [WmbusSceneMeters] = wmbus_view_meters_event,
    [WmbusSceneDetail] = wmbus_view_detail_event,
    [WmbusSceneSettings] = wmbus_view_settings_event,
    [WmbusSceneAbout] = about_event,
    [WmbusSceneKeys] = wmbus_view_keys_event,
    [WmbusSceneExport] = export_event,
    [WmbusSceneClear] = clear_event,
    [WmbusSceneKeyEntry] = wmbus_view_key_entry_event,
};
static void (*const k_on_exit[])(void*) = {
    [WmbusSceneStart] = start_exit,
    [WmbusSceneMeters] = wmbus_view_meters_exit,
    [WmbusSceneDetail] = wmbus_view_detail_exit,
    [WmbusSceneSettings] = wmbus_view_settings_exit,
    [WmbusSceneAbout] = about_exit,
    [WmbusSceneKeys] = wmbus_view_keys_exit,
    [WmbusSceneExport] = export_exit,
    [WmbusSceneClear] = clear_exit,
    [WmbusSceneKeyEntry] = wmbus_view_key_entry_exit,
};
static const SceneManagerHandlers k_scene_handlers = {
    .on_enter_handlers = k_on_enter,
    .on_event_handlers = k_on_event,
    .on_exit_handlers = k_on_exit,
    .scene_num = WmbusScene_Count,
};

/* ------------- view_dispatcher event glue ------------- */
static bool on_custom_event(void* ctx, uint32_t evt) {
    WmbusApp* app = ctx;
    /* Forward to the active scene; meters scene uses this to refresh. */
    return scene_manager_handle_custom_event(app->scene_manager, evt);
}

static bool on_back_event(void* ctx) {
    WmbusApp* app = ctx;
    return scene_manager_handle_back_event(app->scene_manager);
}

/* ------------- App lifecycle ------------- */

static bool key_lookup(void* ctx, uint16_t m, uint32_t id, uint8_t key[16]);

/* What keys a telegram is opened with: none while auto-decrypt is off. */
static WmbusKeyLookup telegram_keys(const WmbusApp* app) {
    return app->settings.auto_decrypt ? key_lookup : NULL;
}

WmbusApp* wmbus_app_alloc(void) {
    WmbusApp* app = malloc(sizeof(WmbusApp));
    memset(app, 0, sizeof(*app));

    wmbus_settings_defaults(&app->settings);
    app->selected = -1;

    app->lock = furi_mutex_alloc(FuriMutexTypeNormal);

    app->gui = furi_record_open(RECORD_GUI);
    app->storage = furi_record_open(RECORD_STORAGE);
    wmbus_settings_load(app->storage, &app->settings);
    wmbus_favourites_load(app->storage, &app->favourites);
    app->notifications = furi_record_open(RECORD_NOTIFICATION);

    app->key_store = key_store_alloc(app->storage);
    key_store_load(app->key_store);
    app->view_dispatcher = view_dispatcher_alloc();
    app->scene_manager = scene_manager_alloc(&k_scene_handlers, app);

    view_dispatcher_set_event_callback_context(app->view_dispatcher, app);
    view_dispatcher_set_custom_event_callback(app->view_dispatcher, on_custom_event);
    view_dispatcher_set_navigation_event_callback(app->view_dispatcher, on_back_event);
    view_dispatcher_set_tick_event_callback(app->view_dispatcher, on_tick_event, 500);

    app->submenu = submenu_alloc();
    /* Not created on demand like the others: it also says that memory is
     * short. */
    app->popup = popup_alloc();

    view_dispatcher_add_view(
        app->view_dispatcher, WmbusViewSubmenu, submenu_get_view(app->submenu));
    view_dispatcher_add_view(app->view_dispatcher, WmbusViewPopup, popup_get_view(app->popup));

    view_dispatcher_attach_to_gui(app->view_dispatcher, app->gui, ViewDispatcherTypeFullscreen);

    /* Last, so the free heap that limits the rows loaded already has the
     * views taken out. The worker and the Scan and Detail screens come
     * later: wmbus_app_pending_heap sets their share aside. */
    wmbus_meters_load(app);
    for(size_t i = 0; i < app->meters.count; i++)
        wmbus_telegram_restore_inner(app->meters.rows[i], telegram_keys(app), app);
    return app;
}

void wmbus_app_free(WmbusApp* app) {
    if(!app) return;
    /* Make sure the LED is off and the radio is parked before we free
     * anything — leaving the cyan blink on after exit was a visible bug. */
    wmbus_scanning_stop(app);
    driver_packs_close();

    /* Closed from outside while they were open. */
    clear_dialog_free(app);
    wmbus_rare_view_close(app);
    wmbus_meter_views_close(app);
    view_dispatcher_remove_view(app->view_dispatcher, WmbusViewSubmenu);
    view_dispatcher_remove_view(app->view_dispatcher, WmbusViewPopup);

    submenu_free(app->submenu);
    popup_free(app->popup);

    scene_manager_free(app->scene_manager);
    view_dispatcher_free(app->view_dispatcher);

    if(app->key_store) key_store_free(app->key_store);

    /* The files last, as a save needs heap that the screens held. The worker
     * is gone, so the table is ours without the lock. */
    for(int i = 0; i < WMBUS_FAVOURITES_MAX && history_log_tick(app); i++) {
    }
    wmbus_log_free();
    if(app->settings_unsaved) wmbus_settings_save(app->storage, &app->settings);
    if(app->favourites_unsaved) wmbus_favourites_save(app->storage, &app->favourites);
    wmbus_meters_save(app);
    meter_table_clear(&app->meters);

    furi_record_close(RECORD_NOTIFICATION);
    furi_record_close(RECORD_STORAGE);
    furi_record_close(RECORD_GUI);
    furi_mutex_free(app->lock);
    free(app);
}

/* Scanning helpers: the LED and the per-telegram alert are the
 * user-visible "actively listening" cues and are gated on scene; the
 * worker stays running across scenes so re-entering Scan is instant. */

static void cues_on(WmbusApp* app) {
    /* Not tied to the LED: with Scan LED off, telegrams still beep. */
    app->alerts_active = true;
    if(app->led_active || !app->settings.scan_led) return;
    furi_hal_light_blink_start(LightGreen | LightBlue, 0xC0, 25, 100);
    app->led_active = true;
}

static void cues_off(WmbusApp* app) {
    app->alerts_active = false;
    if(!app->led_active) return;
    furi_hal_light_blink_stop();
    furi_hal_light_set(LightGreen | LightBlue, 0);
    app->led_active = false;
}

bool wmbus_scanning_start(WmbusApp* app) {
    if(!app->worker) {
        if(!wmbus_heap_has(wmbus_worker_heap())) return false;
        app->worker = wmbus_worker_alloc(app);
        wmbus_worker_start(app->worker, app->settings.mode);
    } else {
        wmbus_worker_retry_external(app->worker);
    }
    cues_on(app);
    return true;
}

void wmbus_scanning_stop(WmbusApp* app) {
    cues_off(app);
    wmbus_worker_free(app->worker);
    app->worker = NULL;
}

void wmbus_scanning_indicator_off(WmbusApp* app) {
    cues_off(app);
}
void wmbus_scanning_indicator_on(WmbusApp* app) {
    cues_on(app);
}

/* ------------- Callbacks of the worker thread ------------- */

void wmbus_app_on_radio_change(WmbusApp* app) {
    app->telegram_seq++;
}

static bool key_lookup(void* ctx, uint16_t m, uint32_t id, uint8_t key[16]) {
    WmbusApp* app = ctx;
    return app->key_store && key_store_lookup(app->key_store, m, id, key);
}

void wmbus_app_open_telegram(WmbusApp* app, WmbusLinkFrame* link, WmbusTelegram* tg) {
    wmbus_telegram_open(link, telegram_keys(app), app, &app->compact, tg);
}

void wmbus_app_on_telegram(WmbusApp* app, const uint8_t* fr, size_t len, int8_t rssi) {
    if(!fr || len < 10 || len > WMBUS_MAX_FRAME) return;

    WmbusLinkFrame link;
    if(!wmbus_link_parse(fr, len, &link)) return;

    furi_mutex_acquire(app->lock, FuriWaitForever);

    /* No driver here: they are only in memory while a page shows a meter. But
     * whether the telegram is encrypted and the key fits is for the list, and a
     * TPL inside an ELL is only seen once that is opened. */
    WmbusTelegram tg;
    wmbus_app_open_telegram(app, &link, &tg);

    /* The SD log is written after the lock is released (an SD write can
     * take 100 ms and would otherwise stall the GUI). It needs no copies:
     * `fr` and `link` are this call's. */
    bool log_request = app->settings.logging;

    /* Update meter row. There is none when the heap is too short for the
     * first one, or no room for a type the user filters out; the telegram is
     * still logged and announced. */
    const uint8_t inner_medium = tg.has_inner ? tg.inner.medium : 0;
    const uint8_t medium = wmbus_shown_medium(link.medium, inner_medium);
    WmbusMeter* mt =
        meters_db_upsert(app, link.M, link.id, meter_type_of(link.M, link.version, medium));
    if(!mt) goto row_done;
    mt->rssi = rssi;
    rssi_hist_push(&mt->rssi_hist, rssi);
    /* Transmit interval: a value restored from meters.csv stays until
     * this session has seen enough gaps to learn its own. */
    const MeterKind kind = tg.encrypted ? MeterKindEncrypted : MeterKindClear;
    if(kind == MeterKindEncrypted) mt->enc_count++;
    meter_gaps_push(&mt->gaps[kind], furi_get_tick());
    uint32_t interval = meter_interval_estimate(&mt->gaps[kind]);
    if(interval) mt->interval_s[kind] = interval;
    mt->last_rtc = furi_hal_rtc_get_timestamp();

    /* The two telegrams of a meter that sends both may differ here (Techem):
     * the one in clear names the meter. */
    if(kind == MeterKindClear || !meter_has_clear(mt)) {
        mt->version = link.version;
        mt->medium = link.medium;
        mt->inner_medium = inner_medium;
    }

    /* As received, for the page that shows it later. */
    if(kind == MeterKindClear || meter_note_encrypted(mt, tg.dec_ok, tg.key_found)) {
        meter_table_set_frame(mt, kind, meters_db_spare(app, 0), fr, len);
        history_log_mark(app, mt, kind);
    }

row_done:
    furi_mutex_release(app->lock);

    if(log_request) wmbus_log_telegram(fr, len, rssi, &link);

    /* Bump the GUI sequence counter so the tick handler redraws. */
    app->telegram_seq++;

    /* Finder: one tone per packet of the meter being looked for, higher as
     * the signal gets stronger; every other telegram stays silent. The
     * note is a static the sequence points to: packets arrive seconds
     * apart, far longer than the 50 ms tone, so rewriting its frequency
     * never races a sequence still playing. Volume and silent mode follow
     * the Flipper's own settings, as for every notification. */
    if(app->finder_active) {
        if(app->settings.sound && link.M == app->detail_manuf && link.id == app->detail_id &&
           app->notifications) {
            static NotificationMessage s_finder_note = {
                .type = NotificationMessageTypeSoundOn,
                .data.sound.frequency = RSSI_FINDER_BASE_HZ,
                .data.sound.volume = 1.0f,
            };
            static const NotificationSequence k_seq_finder = {
                &s_finder_note,
                &message_delay_50,
                &message_sound_off,
                NULL,
            };
            s_finder_note.data.sound.frequency = (float)rssi_finder_hz(rssi);
            notification_message(app->notifications, &k_seq_finder);
        }
        return;
    }

    /* Beep and / or buzz per telegram, as set in the settings, throttled to
     * 800 ms, only on scan views. */
    const bool sound = app->settings.sound, vibration = app->settings.vibration;
    if(app->alerts_active && (sound || vibration)) {
        static uint32_t last_alert_tick = 0;
        uint32_t now = furi_get_tick();
        if((uint32_t)(now - last_alert_tick) >= 800) {
            last_alert_tick = now;
            static const NotificationSequence k_seq_both = {
                &message_vibro_on,
                &message_note_c5,
                &message_delay_50,
                &message_sound_off,
                &message_vibro_off,
                NULL,
            };
            static const NotificationSequence k_seq_sound = {
                &message_note_c5,
                &message_delay_50,
                &message_sound_off,
                NULL,
            };
            static const NotificationSequence k_seq_vibro = {
                &message_vibro_on,
                &message_delay_50,
                &message_vibro_off,
                NULL,
            };
            const NotificationSequence* seq = &k_seq_both;
            if(!vibration)
                seq = &k_seq_sound;
            else if(!sound)
                seq = &k_seq_vibro;
            if(app->notifications) notification_message(app->notifications, seq);
        }
    }
}

/* ------------- Entry point ------------- */

int32_t wmbus_app(void* p) {
    (void)p;
    WmbusApp* app = wmbus_app_alloc();
    scene_manager_next_scene(app->scene_manager, WmbusSceneStart);
    view_dispatcher_run(app->view_dispatcher);
    wmbus_app_free(app);
    return 0;
}
