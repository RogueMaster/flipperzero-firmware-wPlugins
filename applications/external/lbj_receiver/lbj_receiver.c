/**
 * LBJ Receiver: listens to the China Railway train approach warning channel
 * (821.2375 MHz, POCSAG 1200) and lists the trains it hears. Receive only.
 */
#include <furi.h>
#include <gui/gui.h>
#include <gui/view_dispatcher.h>
#include <gui/modules/variable_item_list.h>
#include <notification/notification_messages.h>
#include <storage/storage.h>

#include "lbj_font.h"
#include "lbj_log.h"
#include "lbj_radio.h"
#include "lbj_settings.h"
#include "lbj_store.h"
#include "lbj_timetable.h"
#include "views/lbj_view_detail.h"
#include "views/lbj_view_main.h"
#include "views/lbj_view_sync.h"

#define LBJ_TICK_MS     250
/* A frame is complete just after its transmission has ended, so its signal
 * strength is the strongest of the last two seconds */
#define LBJ_RSSI_HOLD   8
#define LBJ_RSSI_NONE   (-127)
#define LBJ_FRAME_QUEUE 8
/* Look for a new timetable this often while its screen is open */
#define LBJ_SYNC_TICKS  4

typedef enum {
    LbjViewIdMain,
    LbjViewIdDetail,
    LbjViewIdSettings,
    LbjViewIdSync,
} LbjViewId;

typedef enum {
    LbjEventFrame,
    LbjEventOpenDetail,
    LbjEventOpenSettings,
    LbjEventOpenSync,
    LbjEventDetailNewer,
    LbjEventDetailOlder,
} LbjEvent;

typedef struct {
    Gui* gui;
    Storage* storage;
    NotificationApp* notifications;

    ViewDispatcher* view_dispatcher;
    LbjViewMain* view_main;
    LbjViewDetail* view_detail;
    LbjViewSync* view_sync;
    VariableItemList* settings_list;
    VariableItem* timetable_item;
    uint32_t timetable_index; /**< its place in the settings */
    LbjViewId current_view;

    LbjRadio* radio;
    LbjFont* font;
    LbjNames* names;
    LbjLog* log;
    LbjTimetable* timetable;
    FuriMessageQueue* frames; /**< from the receiver thread to the app */

    LbjStore store;
    LbjSettings settings;
    LbjSettings applied; /**< what the radio is running with */
    const char* radio_error;

    int16_t rssi;
    int16_t rssi_hold[LBJ_RSSI_HOLD];
    uint8_t rssi_index;

    uint32_t detail_id; /**< train on the detail screen */
    LbjDetailModel detail;
    uint8_t sync_ticks;
} LbjApp;

static const NotificationSequence lbj_sequence_new_train = {
    &message_display_backlight_on,
    &message_green_255,
    &message_delay_50,
    &message_green_0,
    NULL,
};

/* One beep for a down train, two for an up train */
static const NotificationSequence lbj_sequence_beep_down = {
    &message_note_c7,
    &message_delay_100,
    &message_sound_off,
    NULL,
};

static const NotificationSequence lbj_sequence_beep_up = {
    &message_note_e7,
    &message_delay_50,
    &message_sound_off,
    &message_delay_50,
    &message_note_e7,
    &message_delay_50,
    &message_sound_off,
    NULL,
};

static const char* const lbj_profile_text[LbjRadioProfileCount] = {
    [LbjRadioProfileNarrow] = "58 kHz",
    [LbjRadioProfileMedium] = "102 kHz",
    [LbjRadioProfileWide] = "270 kHz",
};

static const char* const lbj_on_off_text[] = {"Off", "On"};
static const char* const lbj_names_text[] = {"Chinese", "English"};

static void lbj_app_show(LbjApp* app, LbjViewId view) {
    app->current_view = view;
    view_dispatcher_switch_to_view(app->view_dispatcher, view);
}

/* What the timetable is searched for has changed */
static bool lbj_app_train_changed(const LbjTrain* a, const LbjTrain* b) {
    return a->id != b->id || ((a->flags ^ b->flags) & (LbjHasTrain | LbjHasClass)) ||
           a->number_unsure != b->number_unsure || strcmp(a->number, b->number) != 0 ||
           strcmp(a->train_class, b->train_class) != 0;
}

/* Origin and destination, for a number that is certain and has its class letter:
 * without the letter it may be any of several trains */
static void lbj_app_find_ends(LbjApp* app, const LbjTrain* train) {
    LbjDetailModel* detail = &app->detail;
    LbjTrainEnds ends;

    detail->origin_cells = 0;
    detail->destination_cells = 0;
    detail->origin_text[0] = '\0';
    detail->destination_text[0] = '\0';
    if(!(train->flags & LbjHasTrain) || !(train->flags & LbjHasClass) || train->number_unsure ||
       !lbj_timetable_find(app->timetable, train->train_class, train->number, &ends)) {
        return;
    }
    if(!app->settings.english ||
       !lbj_names_get(app->names, ends.origin, LBJ_STATION_BYTES, detail->origin_text) ||
       !lbj_names_get(app->names, ends.destination, LBJ_STATION_BYTES, detail->destination_text)) {
        detail->origin_cells =
            lbj_font_render_station(app->font, ends.origin, detail->origin_glyphs);
        detail->destination_cells =
            lbj_font_render_station(app->font, ends.destination, detail->destination_glyphs);
    }
}

static void lbj_app_find_route(LbjApp* app, const LbjTrain* train) {
    LbjDetailModel* detail = &app->detail;

    detail->route_cells = 0;
    detail->route_text[0] = '\0';
    if(!(train->flags & LbjHasRoute)) return;
    if(!app->settings.english ||
       !lbj_names_get(app->names, train->route, LBJ_ROUTE_BYTES, detail->route_text)) {
        detail->route_cells = lbj_font_render_route(app->font, train->route, detail->route_glyphs);
    }
}

static void lbj_app_refresh_detail(LbjApp* app) {
    LbjDetailModel* detail = &app->detail;

    int index = lbj_store_find(&app->store, app->detail_id);
    if(index >= 0) {
        const LbjTrain* train = &app->store.trains[index];
        /* Names come from the SD card: fetch them only when they change */
        bool route_changed = detail->train.id != train->id ||
                             ((detail->train.flags ^ train->flags) & LbjHasRoute) ||
                             memcmp(detail->train.route, train->route, LBJ_ROUTE_BYTES) != 0;
        bool train_changed = lbj_app_train_changed(&detail->train, train);
        detail->train = *train;
        detail->position = (uint8_t)(index + 1);
        if(route_changed) lbj_app_find_route(app, train);
        if(train_changed) lbj_app_find_ends(app, train);
    } else {
        /* Pushed out of the list by newer trains: keep showing what was known */
        detail->position = 0;
    }
    detail->total = app->store.count;
    detail->now = furi_get_tick();

    lbj_view_detail_update(app->view_detail, detail);
}

static void lbj_app_refresh(LbjApp* app) {
    LbjRadioStats stats;
    lbj_radio_get_stats(app->radio, &stats);

    LbjStatus status = {
        .now = furi_get_tick(),
        .rssi = app->rssi,
        .external = lbj_radio_is_external(app->radio),
        .error = app->radio_error,
        .sync_count = stats.sync_count,
        .codewords = stats.codewords,
        .have_time = app->store.have_time,
        .hour = app->store.hour,
        .minute = app->store.minute,
    };
    lbj_view_main_update(app->view_main, &app->store, &status);

    if(app->current_view == LbjViewIdDetail) lbj_app_refresh_detail(app);
}

static void lbj_app_start_radio(LbjApp* app) {
    lbj_radio_stop(app->radio);
    bool ok = lbj_radio_start(
        app->radio, (LbjRadioProfile)app->settings.profile, app->settings.trim_khz * 1000);
    app->radio_error = ok ? NULL : "821 MHz not allowed";
    app->applied = app->settings;

    app->rssi = LBJ_RSSI_NONE;
    for(size_t i = 0; i < LBJ_RSSI_HOLD; i++)
        app->rssi_hold[i] = LBJ_RSSI_NONE;
}

static int16_t lbj_app_peak_rssi(const LbjApp* app) {
    int16_t peak = LBJ_RSSI_NONE;
    for(size_t i = 0; i < LBJ_RSSI_HOLD; i++) {
        if(app->rssi_hold[i] > peak) peak = app->rssi_hold[i];
    }
    return peak;
}

static void lbj_app_notify(LbjApp* app, LbjStoreResult result, const LbjFrame* frame) {
    if(result != LbjStoreNew) {
        notification_message(app->notifications, &sequence_blink_blue_10);
        return;
    }

    notification_message(app->notifications, &lbj_sequence_new_train);
    if(app->settings.vibro) notification_message(app->notifications, &sequence_single_vibro);
    if(app->settings.sound) {
        bool up = (frame->flags & LbjHasDirection) && frame->function == LBJ_FUNC_UP;
        if(up) {
            notification_message(app->notifications, &lbj_sequence_beep_up);
        } else {
            notification_message(app->notifications, &lbj_sequence_beep_down);
        }
    }
}

static void lbj_app_process_frames(LbjApp* app) {
    LbjFrame frame;
    bool any = false;

    while(furi_message_queue_get(app->frames, &frame, 0) == FuriStatusOk) {
        int16_t rssi = lbj_app_peak_rssi(app);
        LbjStoreResult result = lbj_store_add(&app->store, &frame, furi_get_tick(), rssi, NULL);
        if(app->settings.log) lbj_log_write(app->log, &frame, rssi);
        lbj_app_notify(app, result, &frame);
        any = true;
    }

    if(any) lbj_app_refresh(app);
}

/* Runs in the receiver thread */
static void lbj_app_frame_callback(const LbjFrame* frame, void* context) {
    LbjApp* app = context;
    if(furi_message_queue_put(app->frames, frame, 0) == FuriStatusOk) {
        view_dispatcher_send_custom_event(app->view_dispatcher, LbjEventFrame);
    }
}

static void lbj_app_open_detail(LbjApp* app) {
    uint32_t id = lbj_view_main_get_selected(app->view_main);
    if(!id) return;

    app->detail_id = id;
    memset(&app->detail, 0, sizeof(app->detail));
    lbj_timetable_rescan(app->timetable);
    lbj_app_refresh_detail(app);
    lbj_app_show(app, LbjViewIdDetail);
}

static void lbj_app_refresh_sync(LbjApp* app) {
    lbj_timetable_rescan(app->timetable);
    const LbjTimetableInfo* info = lbj_timetable_get_info(app->timetable);
    lbj_view_sync_update(app->view_sync, info);

    char text[12];
    if(info->date) {
        lbj_format_date(text, sizeof(text), info->date);
    } else {
        snprintf(text, sizeof(text), "none");
    }
    variable_item_set_current_value_text(app->timetable_item, text);
}

static void lbj_app_detail_step(LbjApp* app, bool older) {
    if(app->store.count == 0) return;

    int index = lbj_store_find(&app->store, app->detail_id);
    if(index < 0) {
        index = 0;
    } else if(older) {
        if(index + 1 < app->store.count) index++;
    } else {
        if(index > 0) index--;
    }
    app->detail_id = app->store.trains[index].id;
    lbj_app_refresh_detail(app);
}

static bool lbj_app_custom_event_callback(void* context, uint32_t event) {
    LbjApp* app = context;

    switch(event) {
    case LbjEventFrame:
        lbj_app_process_frames(app);
        return true;
    case LbjEventOpenDetail:
        lbj_app_open_detail(app);
        return true;
    case LbjEventOpenSettings:
        lbj_app_show(app, LbjViewIdSettings);
        return true;
    case LbjEventOpenSync:
        lbj_app_refresh_sync(app);
        lbj_app_show(app, LbjViewIdSync);
        return true;
    case LbjEventDetailNewer:
        lbj_app_detail_step(app, false);
        return true;
    case LbjEventDetailOlder:
        lbj_app_detail_step(app, true);
        return true;
    default:
        return false;
    }
}

/* Back: from the list it leaves the app, from the timetable it returns to the
 * settings, from anywhere else to the list */
static bool lbj_app_navigation_callback(void* context) {
    LbjApp* app = context;

    if(app->current_view == LbjViewIdMain) return false;

    if(app->current_view == LbjViewIdSync) {
        lbj_app_show(app, LbjViewIdSettings);
        return true;
    }

    if(app->current_view == LbjViewIdSettings) {
        lbj_settings_save(app->storage, &app->settings);
        if(app->settings.profile != app->applied.profile ||
           app->settings.trim_khz != app->applied.trim_khz) {
            lbj_app_start_radio(app);
        }
    }
    lbj_app_show(app, LbjViewIdMain);
    lbj_app_refresh(app);
    return true;
}

static void lbj_app_tick_callback(void* context) {
    LbjApp* app = context;

    app->rssi = lbj_radio_get_rssi(app->radio);
    app->rssi_hold[app->rssi_index] = app->rssi;
    app->rssi_index = (app->rssi_index + 1) % LBJ_RSSI_HOLD;

    lbj_app_refresh(app);

    if(app->current_view == LbjViewIdSync && ++app->sync_ticks >= LBJ_SYNC_TICKS) {
        app->sync_ticks = 0;
        lbj_app_refresh_sync(app);
    }
}

static void lbj_app_main_callback(LbjViewMainEvent event, void* context) {
    LbjApp* app = context;
    view_dispatcher_send_custom_event(
        app->view_dispatcher,
        (event == LbjViewMainEventOpen) ? LbjEventOpenDetail : LbjEventOpenSettings);
}

static void lbj_app_detail_callback(LbjViewDetailEvent event, void* context) {
    LbjApp* app = context;
    view_dispatcher_send_custom_event(
        app->view_dispatcher,
        (event == LbjViewDetailEventNewer) ? LbjEventDetailNewer : LbjEventDetailOlder);
}

static void lbj_app_profile_changed(VariableItem* item) {
    LbjApp* app = variable_item_get_context(item);
    uint8_t index = variable_item_get_current_value_index(item);
    app->settings.profile = index;
    variable_item_set_current_value_text(item, lbj_profile_text[index]);
}

static void lbj_app_set_trim_text(VariableItem* item, int8_t trim_khz) {
    char text[12];
    snprintf(text, sizeof(text), "%+d kHz", trim_khz);
    variable_item_set_current_value_text(item, text);
}

static void lbj_app_trim_changed(VariableItem* item) {
    LbjApp* app = variable_item_get_context(item);
    app->settings.trim_khz =
        (int8_t)((int8_t)variable_item_get_current_value_index(item) - LBJ_TRIM_MAX_KHZ);
    lbj_app_set_trim_text(item, app->settings.trim_khz);
}

static void lbj_app_sound_changed(VariableItem* item) {
    LbjApp* app = variable_item_get_context(item);
    app->settings.sound = variable_item_get_current_value_index(item) != 0;
    variable_item_set_current_value_text(item, lbj_on_off_text[app->settings.sound]);
}

static void lbj_app_vibro_changed(VariableItem* item) {
    LbjApp* app = variable_item_get_context(item);
    app->settings.vibro = variable_item_get_current_value_index(item) != 0;
    variable_item_set_current_value_text(item, lbj_on_off_text[app->settings.vibro]);
}

static void lbj_app_log_changed(VariableItem* item) {
    LbjApp* app = variable_item_get_context(item);
    app->settings.log = variable_item_get_current_value_index(item) != 0;
    variable_item_set_current_value_text(item, lbj_on_off_text[app->settings.log]);
}

static void lbj_app_names_changed(VariableItem* item) {
    LbjApp* app = variable_item_get_context(item);
    app->settings.english = variable_item_get_current_value_index(item) != 0;
    variable_item_set_current_value_text(item, lbj_names_text[app->settings.english]);
}

static void lbj_app_settings_enter(void* context, uint32_t index) {
    LbjApp* app = context;
    if(index == app->timetable_index) {
        view_dispatcher_send_custom_event(app->view_dispatcher, LbjEventOpenSync);
    }
}

static void lbj_app_build_settings(LbjApp* app) {
    VariableItemList* list = app->settings_list;
    VariableItem* item;

    item = variable_item_list_add(
        list, "Bandwidth", LbjRadioProfileCount, lbj_app_profile_changed, app);
    variable_item_set_current_value_index(item, app->settings.profile);
    variable_item_set_current_value_text(item, lbj_profile_text[app->settings.profile]);

    item = variable_item_list_add(
        list, "Freq trim", LBJ_TRIM_MAX_KHZ * 2 + 1, lbj_app_trim_changed, app);
    variable_item_set_current_value_index(
        item, (uint8_t)(app->settings.trim_khz + LBJ_TRIM_MAX_KHZ));
    lbj_app_set_trim_text(item, app->settings.trim_khz);

    item = variable_item_list_add(list, "Sound", 2, lbj_app_sound_changed, app);
    variable_item_set_current_value_index(item, app->settings.sound);
    variable_item_set_current_value_text(item, lbj_on_off_text[app->settings.sound]);

    item = variable_item_list_add(list, "Vibro", 2, lbj_app_vibro_changed, app);
    variable_item_set_current_value_index(item, app->settings.vibro);
    variable_item_set_current_value_text(item, lbj_on_off_text[app->settings.vibro]);

    item = variable_item_list_add(list, "Log to SD", 2, lbj_app_log_changed, app);
    variable_item_set_current_value_index(item, app->settings.log);
    variable_item_set_current_value_text(item, lbj_on_off_text[app->settings.log]);

    item = variable_item_list_add(list, "Names", 2, lbj_app_names_changed, app);
    variable_item_set_current_value_index(item, app->settings.english);
    variable_item_set_current_value_text(item, lbj_names_text[app->settings.english]);

    /* One value, so no arrows: OK opens its screen */
    app->timetable_item = variable_item_list_add(list, "Timetable", 1, NULL, app);
    app->timetable_index = 6;
    variable_item_list_set_enter_callback(list, lbj_app_settings_enter, app);
}

static LbjApp* lbj_app_alloc(void) {
    LbjApp* app = malloc(sizeof(LbjApp));
    memset(app, 0, sizeof(LbjApp));

    app->gui = furi_record_open(RECORD_GUI);
    app->storage = furi_record_open(RECORD_STORAGE);
    app->notifications = furi_record_open(RECORD_NOTIFICATION);

    lbj_store_init(&app->store);
    lbj_settings_load(app->storage, &app->settings);
    app->font = lbj_font_alloc(app->storage);
    app->names = lbj_names_alloc(app->storage);
    app->log = lbj_log_alloc(app->storage, app->font);
    app->timetable = lbj_timetable_alloc(app->storage);
    app->frames = furi_message_queue_alloc(LBJ_FRAME_QUEUE, sizeof(LbjFrame));

    app->view_dispatcher = view_dispatcher_alloc();
    view_dispatcher_set_event_callback_context(app->view_dispatcher, app);
    view_dispatcher_set_custom_event_callback(app->view_dispatcher, lbj_app_custom_event_callback);
    view_dispatcher_set_navigation_event_callback(
        app->view_dispatcher, lbj_app_navigation_callback);
    view_dispatcher_set_tick_event_callback(
        app->view_dispatcher, lbj_app_tick_callback, LBJ_TICK_MS);

    app->view_main = lbj_view_main_alloc();
    lbj_view_main_set_callback(app->view_main, lbj_app_main_callback, app);
    view_dispatcher_add_view(
        app->view_dispatcher, LbjViewIdMain, lbj_view_main_get_view(app->view_main));

    app->view_detail = lbj_view_detail_alloc();
    lbj_view_detail_set_callback(app->view_detail, lbj_app_detail_callback, app);
    view_dispatcher_add_view(
        app->view_dispatcher, LbjViewIdDetail, lbj_view_detail_get_view(app->view_detail));

    app->settings_list = variable_item_list_alloc();
    lbj_app_build_settings(app);
    view_dispatcher_add_view(
        app->view_dispatcher, LbjViewIdSettings, variable_item_list_get_view(app->settings_list));

    app->view_sync = lbj_view_sync_alloc();
    view_dispatcher_add_view(
        app->view_dispatcher, LbjViewIdSync, lbj_view_sync_get_view(app->view_sync));
    lbj_app_refresh_sync(app);

    view_dispatcher_attach_to_gui(app->view_dispatcher, app->gui, ViewDispatcherTypeFullscreen);

    app->radio = lbj_radio_alloc(lbj_app_frame_callback, app);

    return app;
}

static void lbj_app_free(LbjApp* app) {
    /* The radio first: nothing may call back into what is freed below */
    lbj_radio_free(app->radio);

    view_dispatcher_remove_view(app->view_dispatcher, LbjViewIdSync);
    view_dispatcher_remove_view(app->view_dispatcher, LbjViewIdSettings);
    view_dispatcher_remove_view(app->view_dispatcher, LbjViewIdDetail);
    view_dispatcher_remove_view(app->view_dispatcher, LbjViewIdMain);
    lbj_view_sync_free(app->view_sync);
    variable_item_list_free(app->settings_list);
    lbj_view_detail_free(app->view_detail);
    lbj_view_main_free(app->view_main);
    view_dispatcher_free(app->view_dispatcher);

    furi_message_queue_free(app->frames);
    lbj_timetable_free(app->timetable);
    lbj_log_free(app->log);
    lbj_names_free(app->names);
    lbj_font_free(app->font);

    furi_record_close(RECORD_NOTIFICATION);
    furi_record_close(RECORD_STORAGE);
    furi_record_close(RECORD_GUI);

    free(app);
}

int32_t lbj_receiver_app(void* p) {
    UNUSED(p);

    LbjApp* app = lbj_app_alloc();

    lbj_app_start_radio(app);
    lbj_app_show(app, LbjViewIdMain);
    lbj_app_refresh(app);

    view_dispatcher_run(app->view_dispatcher);

    lbj_app_free(app);
    return 0;
}
