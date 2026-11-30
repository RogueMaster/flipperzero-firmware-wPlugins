#include "flipperlog.h"

#include <furi_hal.h>

#include "config.h"

#define SECONDS_PER_MINUTE 60
#define SECONDS_PER_HOUR   3600
#define MILLISECONDS_PER_S 1000

static bool flipperlog_app_should_alert(const FlipperLogApp* app, FlipperLogRecordType type) {
    const uint32_t alert = app->applied_settings.values[FlipperLogSettingAlert];

    if(alert == FlipperLogAlertError) {
        return type == FlipperLogRecordTypeError;
    }

    if(alert == FlipperLogAlertWarn) {
        return type == FlipperLogRecordTypeWarn || type == FlipperLogRecordTypeError;
    }

    return false;
}

static void flipperlog_app_alert(FlipperLogApp* app) {
    const uint32_t* values = app->applied_settings.values;
    const uint32_t now = furi_get_tick();

    // ? a burst of errors would queue one vibration per line and keep buzzing long after it
    if(now - app->last_alert_tick < furi_ms_to_ticks(FLIPPERLOG_ALERT_INTERVAL_MS)) {
        return;
    }
    app->last_alert_tick = now;

    if(values[FlipperLogSettingAlertVibration]) {
        notification_message(app->notifications, &sequence_single_vibro);
    }

    if(values[FlipperLogSettingAlertLed]) {
        notification_message(app->notifications, &sequence_blink_red_100);
    }
}

static uint32_t flipperlog_app_clock_seconds(void) {
    DateTime now;

    furi_hal_rtc_get_datetime(&now);

    return now.hour * SECONDS_PER_HOUR + now.minute * SECONDS_PER_MINUTE + now.second;
}

static void flipperlog_app_on_line(const char* line, size_t length, void* context) {
    FlipperLogApp* app = context;
    FlipperLogRecord record;

    flipperlog_record_parse(line, &record);
    flipperlog_stats_add(app->stats, &record);

    // ? the dolphin gets its experience once per launch, when a device really sends something
    if(!app->usage_rewarded) {
        app->usage_rewarded = true;
        dolphin_deed(DolphinDeedGpioUartBridge);
    }

    const char* text = record.type == FlipperLogRecordTypeRaw ? line : record.payload;
    flipperlog_store_push(
        app->store,
        record.type,
        record.uptime,
        flipperlog_app_clock_seconds(),
        text,
        length - (size_t)(text - line));

    if(flipperlog_app_should_alert(app, record.type)) {
        flipperlog_app_alert(app);
    }

    flipperlog_view_log_refresh(app->view_log);
}

static bool flipperlog_app_on_custom_event(void* context, uint32_t event) {
    FlipperLogApp* app = context;

    return scene_manager_handle_custom_event(app->scene_manager, event);
}

static bool flipperlog_app_on_back_event(void* context) {
    FlipperLogApp* app = context;

    return scene_manager_handle_back_event(app->scene_manager);
}

static void flipperlog_app_on_tick(void* context) {
    FlipperLogApp* app = context;

    scene_manager_handle_tick_event(app->scene_manager);
}

void flipperlog_app_apply_settings(FlipperLogApp* app) {
    const uint32_t* values = app->settings.values;
    const uint32_t* applied = app->applied_settings.values;
    const bool reopen = app->uart_status == FlipperLogUartStatusClosed ||
                        values[FlipperLogSettingPort] != applied[FlipperLogSettingPort] ||
                        values[FlipperLogSettingBaudRate] != applied[FlipperLogSettingBaudRate];
    const FlipperLogViewLogOptions options = {
        .min_level = values[FlipperLogSettingMinLevel],
        .show_other = values[FlipperLogSettingOtherLines],
        .show_heartbeat = values[FlipperLogSettingHeartbeatLines],
        .panel = values[FlipperLogSettingSidePanel],
        .level_label = values[FlipperLogSettingLevelLabel],
        .time = values[FlipperLogSettingTime],
        .offline_after_ms = values[FlipperLogSettingOfflineAfter] * MILLISECONDS_PER_S,
    };

    flipperlog_store_set_capacity(app->store, values[FlipperLogSettingScrollback]);

    if(reopen) {
        flipperlog_uart_close(app->uart);
        app->uart_status = flipperlog_uart_open(
            app->uart, values[FlipperLogSettingPort], values[FlipperLogSettingBaudRate]);
    }

    flipperlog_view_log_set_connection(
        app->view_log,
        app->uart_status,
        flipperlog_settings_rx_pin(&app->settings),
        values[FlipperLogSettingBaudRate]);
    flipperlog_view_log_set_options(app->view_log, &options);

    app->applied_settings = app->settings;
}

void flipperlog_app_clear_log(FlipperLogApp* app) {
    flipperlog_store_clear(app->store);
    flipperlog_stats_reset(app->stats);
    flipperlog_view_log_follow(app->view_log);
}

static FlipperLogApp* flipperlog_app_alloc(void) {
    FlipperLogApp* app = malloc(sizeof(FlipperLogApp));

    flipperlog_settings_load(&app->settings);

    app->gui = furi_record_open(RECORD_GUI);
    app->notifications = furi_record_open(RECORD_NOTIFICATION);

    // ? the expansion module service listens on the same pins until it is switched off
    app->expansion = furi_record_open(RECORD_EXPANSION);
    expansion_disable(app->expansion);

    app->store = flipperlog_store_alloc(app->settings.values[FlipperLogSettingScrollback]);
    app->stats = flipperlog_stats_alloc();
    app->uart = flipperlog_uart_alloc(flipperlog_app_on_line, app);

    app->view_dispatcher = view_dispatcher_alloc();
    app->scene_manager = scene_manager_alloc(&flipperlog_scene_handlers, app);
    view_dispatcher_set_event_callback_context(app->view_dispatcher, app);
    view_dispatcher_set_custom_event_callback(
        app->view_dispatcher, flipperlog_app_on_custom_event);
    view_dispatcher_set_navigation_event_callback(
        app->view_dispatcher, flipperlog_app_on_back_event);
    view_dispatcher_set_tick_event_callback(
        app->view_dispatcher,
        flipperlog_app_on_tick,
        furi_ms_to_ticks(FLIPPERLOG_REFRESH_INTERVAL_MS));

    app->view_log = flipperlog_view_log_alloc(app->store, app->stats);
    view_dispatcher_add_view(
        app->view_dispatcher, FlipperLogViewIdLog, flipperlog_view_log_get_view(app->view_log));

    app->submenu = submenu_alloc();
    view_dispatcher_add_view(
        app->view_dispatcher, FlipperLogViewIdMenu, submenu_get_view(app->submenu));

    app->variable_item_list = variable_item_list_alloc();
    view_dispatcher_add_view(
        app->view_dispatcher,
        FlipperLogViewIdSettings,
        variable_item_list_get_view(app->variable_item_list));

    app->widget = widget_alloc();
    view_dispatcher_add_view(
        app->view_dispatcher, FlipperLogViewIdWidget, widget_get_view(app->widget));

    view_dispatcher_attach_to_gui(app->view_dispatcher, app->gui, ViewDispatcherTypeFullscreen);

    return app;
}

static void flipperlog_app_free(FlipperLogApp* app) {
    // * the worker thread draws into the log view, so it stops before any view is freed
    flipperlog_uart_free(app->uart);

    view_dispatcher_remove_view(app->view_dispatcher, FlipperLogViewIdLog);
    view_dispatcher_remove_view(app->view_dispatcher, FlipperLogViewIdMenu);
    view_dispatcher_remove_view(app->view_dispatcher, FlipperLogViewIdSettings);
    view_dispatcher_remove_view(app->view_dispatcher, FlipperLogViewIdWidget);

    flipperlog_view_log_free(app->view_log);
    submenu_free(app->submenu);
    variable_item_list_free(app->variable_item_list);
    widget_free(app->widget);

    scene_manager_free(app->scene_manager);
    view_dispatcher_free(app->view_dispatcher);

    flipperlog_stats_free(app->stats);
    flipperlog_store_free(app->store);

    expansion_enable(app->expansion);
    furi_record_close(RECORD_EXPANSION);
    furi_record_close(RECORD_NOTIFICATION);
    furi_record_close(RECORD_GUI);

    free(app);
}

int32_t flipperlog_app(void* p) {
    UNUSED(p);

    FlipperLogApp* app = flipperlog_app_alloc();

    dolphin_deed(DolphinDeedPluginStart);

    flipperlog_app_apply_settings(app);
    scene_manager_next_scene(app->scene_manager, FlipperLogSceneLog);
    view_dispatcher_run(app->view_dispatcher);

    flipperlog_app_free(app);

    return 0;
}
