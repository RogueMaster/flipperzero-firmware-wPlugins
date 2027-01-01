/*
 * Flipatmo: receiver for Netatmo weather and heating modules (869.0 MHz).
 *
 * Passively receives the 2-FSK link between a Netatmo base station and its modules with
 * the internal CC1101 and shows the values.
 */
#include "app.h"

#include <notification/notification_messages.h>

uint32_t back_to_main(void* context) {
    UNUSED(context);
    return ViewIdMain;
}

uint32_t back_to_config(void* context) {
    UNUSED(context);
    return ViewIdConfig;
}

uint32_t back_to_device(void* context) {
    UNUSED(context);
    return ViewIdDevice;
}

uint32_t back_to_calibration(void* context) {
    UNUSED(context);
    return ViewIdCalibrateMenu;
}

void question_set(
    App* app,
    const char* no,
    const char* yes,
    DialogExResultCallback result,
    ViewNavigationCallback back) {
    DialogEx* dialog = app->question;
    app->question_result = result;
    dialog_ex_set_header(dialog, app->question_header, 64, 4, AlignCenter, AlignTop);
    dialog_ex_set_text(dialog, app->question_text, 64, 33, AlignCenter, AlignCenter);
    dialog_ex_set_left_button_text(dialog, no);
    dialog_ex_set_right_button_text(dialog, yes);
    dialog_ex_set_result_callback(dialog, result);
    view_set_previous_callback(dialog_ex_get_view(dialog), back);
}

void question_open(App* app) {
    view_dispatcher_switch_to_view(app->dispatcher, ViewIdQuestion);
}

void show_result(App* app, bool ok) {
    notification_message(app->notifications, ok ? &sequence_success : &sequence_error);
}

/* FAP_VERSION comes from application.fam. */
static Widget* about_alloc(void) {
    static const char* const lines[] = {
        "Unofficial receiver for Netatmo",
        "weather and heating modules.",
        "github.com/orbman7/flipatmo",
    };
    static const uint8_t y[] = {19, 29, 46};
    Widget* widget = widget_alloc();
    widget_add_string_element(
        widget, 64, 2, AlignCenter, AlignTop, FontPrimary, "Flipatmo " FAP_VERSION);
    for(uint8_t i = 0; i < COUNT_OF(lines); ++i) {
        widget_add_string_element(
            widget, 64, y[i], AlignCenter, AlignTop, FontSecondary, lines[i]);
    }
    view_set_previous_callback(widget_get_view(widget), back_to_config);
    return widget;
}

static void tick_event_callback(void* context) {
    App* app = context;
    scan_finish(app);
    history_finish(app);
    data_delete_daily(app);
    csv_append_settings(app);
    arrange_sensors(app);
    if(app->trend) trend_update(app);
    saver_update(app);
}

static bool custom_event_callback(void* context, uint32_t event) {
    App* app = context;
    if(event == EVENT_WAKE) {
        saver_update(app);
        return true;
    }
    if(event != EVENT_FRAME) return false;

    RxFrame frame;
    while(furi_message_queue_get(app->rx_queue, &frame, 0) == FuriStatusOk) {
        /* It may have been waiting here while its device was blocked. */
        if(is_blocked(app, frame.reading.id)) continue;
        /* Also of a hidden base: this is shown with its modules. */
        if(frame.reading.kind == NetatmoKindBase) note_answers(app, &frame.reading);
        if(!is_shown(app, frame.reading.id)) continue;
        if(app->hide_bases && frame.reading.kind == NetatmoKindBase) continue;
        correct_kind(app, &frame.reading);
        if(apply_frame(app, &frame)) {
            notification_message(app->notifications, &sequence_blink_green_100);
        }
        refresh_view(app->view_main); /* shows the mark at once */
        FURI_LOG_I(
            TAG,
            "%s id=%08lX sync=%04X rssi=%d restarts=%lu",
            netatmo_kind_info(frame.reading.kind)->name,
            (unsigned long)frame.reading.id,
            frame.reading.sync,
            frame.rssi,
            (unsigned long)app->rx_restarts);
        char hex[NETATMO_FRAME_MAX * 2 + 1];
        for(uint8_t i = 0; i < frame.reading.raw_size; ++i) {
            snprintf(&hex[i * 2], 3, "%02X", frame.reading.raw[i]);
        }
        FURI_LOG_I(TAG, "raw %s", hex);
        if(frame.reading.fields & NetatmoFieldCo2) {
            calibrate_low(app, frame.reading.id, frame.reading.co2_raw);
            calibrate_auto(app, frame.reading.id);
            co2_alarm(app, frame.reading.id);
        }
        csv_append(app, &frame);
    }
    return true;
}

static void refresh_timer_callback(void* context) {
    App* app = context;
    int32_t rssi = (int32_t)furi_hal_subghz_get_rssi();
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    app->last_rssi_dbm = rssi;
    app->blink_on = !app->blink_on;
    furi_mutex_release(app->mutex);
    refresh_view(app->view_main);
    refresh_view(app->view_detail);
    refresh_view(app->view_report);
    refresh_view(app->view_trend);
    view_port_update(app->saver);
}

static void list_enter(void* context) {
    ((App*)context)->list_shown = true;
}

static void list_exit(void* context) {
    ((App*)context)->list_shown = false;
}

static void detail_enter(void* context) {
    ((App*)context)->detail_shown = true;
}

static void detail_exit(void* context) {
    ((App*)context)->detail_shown = false;
}

static View* create_view(App* app, ViewDrawCallback draw, ViewInputCallback input) {
    View* view = view_alloc();
    view_set_context(view, app); /* input callbacks receive this */
    view_allocate_model(view, ViewModelTypeLockFree, sizeof(App*));
    with_view_model(view, App * *model, { *model = app; }, false);
    view_set_draw_callback(view, draw);
    view_set_input_callback(view, input);
    return view;
}

static App* app_alloc(void) {
    App* app = malloc(sizeof(App));
    memset(app, 0, sizeof(App));

    app->mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    app->sd_mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    app->rx_queue = furi_message_queue_alloc(8, sizeof(RxFrame));

    app->notifications = furi_record_open(RECORD_NOTIFICATION);
    app->gui = furi_record_open(RECORD_GUI);

    app->view_main = create_view(app, draw_main, main_input_callback);
    view_set_enter_callback(app->view_main, list_enter);
    view_set_exit_callback(app->view_main, list_exit);
    app->view_detail = create_view(app, draw_detail, detail_input_callback);
    view_set_enter_callback(app->view_detail, detail_enter);
    view_set_exit_callback(app->view_detail, detail_exit);
    app->view_report = create_view(app, draw_report, report_input_callback);
    app->view_trend = create_view(app, draw_trend, trend_input_callback);

    data_move_old();
    config_load(app);
    app->config_list = config_list_alloc(app);
    app->view_calibrate = create_view(app, draw_calibrate, calibrate_input_callback);
    app->calibrate_number = number_input_alloc();
    view_set_previous_callback(number_input_get_view(app->calibrate_number), back_to_calibration);
    app->question = dialog_ex_alloc();
    dialog_ex_set_context(app->question, app);
    app->view_device = create_view(app, draw_device, device_input_callback);
    app->name_input = name_input_alloc();
    app->about = about_alloc();

    app->dispatcher = view_dispatcher_alloc();
    view_dispatcher_set_event_callback_context(app->dispatcher, app);
    view_dispatcher_set_custom_event_callback(app->dispatcher, custom_event_callback);
    view_dispatcher_set_tick_event_callback(
        app->dispatcher, tick_event_callback, furi_ms_to_ticks(250));
    View* const views[ViewIdCount] = {
        [ViewIdMain] = app->view_main,
        [ViewIdDetail] = app->view_detail,
        [ViewIdConfig] = variable_item_list_get_view(app->config_list),
        [ViewIdCalibrateMenu] = app->view_calibrate,
        [ViewIdCalibrateNumber] = number_input_get_view(app->calibrate_number),
        [ViewIdReport] = app->view_report,
        [ViewIdTrend] = app->view_trend,
        [ViewIdQuestion] = dialog_ex_get_view(app->question),
        [ViewIdDevice] = app->view_device,
        [ViewIdName] = text_input_get_view(app->name_input),
        [ViewIdAbout] = widget_get_view(app->about),
    };
    for(uint32_t id = 0; id < ViewIdCount; ++id)
        view_dispatcher_add_view(app->dispatcher, id, views[id]);
    view_dispatcher_attach_to_gui(app->dispatcher, app->gui, ViewDispatcherTypeFullscreen);
    saver_start(app);

    /* Bring the radio up *before* the main view is shown: radio_start() takes
     * tens of milliseconds and nothing repaints until the 500 ms timer tick,
     * so switching first paints "radio error" for about half a second. */
    co2_cal_load(app);
    blocklist_load(app);
    names_load(app);
    app->stream.blocked = app->blocked;
    app->stream.blocked_max = BLOCK_MAX;
    csv_start(app);
    radio_start(app);

    view_dispatcher_switch_to_view(app->dispatcher, ViewIdMain);

    app->timer = furi_timer_alloc(refresh_timer_callback, FuriTimerTypePeriodic, app);
    furi_timer_start(app->timer, furi_ms_to_ticks(REFRESH_MS));

    return app;
}

static void app_free(App* app) {
    furi_timer_stop(app->timer);
    furi_timer_free(app->timer);

    radio_stop(app);
    scan_stop(app);
    csv_stop(app);
    saver_stop(app);
    if(app->report) report_close(app);
    if(app->trend) trend_close(app);
    clear_sensors(app);

    for(uint32_t id = 0; id < ViewIdCount; ++id)
        view_dispatcher_remove_view(app->dispatcher, id);
    view_free(app->view_main);
    view_free(app->view_detail);
    view_free(app->view_report);
    view_free(app->view_trend);
    variable_item_list_free(app->config_list);
    view_free(app->view_calibrate);
    number_input_free(app->calibrate_number);
    dialog_ex_free(app->question);
    view_free(app->view_device);
    text_input_free(app->name_input);
    widget_free(app->about);
    view_dispatcher_free(app->dispatcher);

    furi_record_close(RECORD_GUI);
    furi_record_close(RECORD_NOTIFICATION);
    furi_message_queue_free(app->rx_queue);
    furi_mutex_free(app->mutex);
    furi_mutex_free(app->sd_mutex);
    free(app);
}

int32_t flipatmo_app(void* p) {
    UNUSED(p);
    App* app = app_alloc();
    view_dispatcher_run(app->dispatcher);
    app_free(app);
    return 0;
}
