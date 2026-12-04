#include "signal_school_i.h"

#define TICK_PERIOD_MS          100
#define DEFAULT_FREQUENCY_INDEX 1 /* 433.92 MHz, the most common band for remotes */

static bool on_custom_event(void* context, uint32_t event) {
    SignalSchoolApp* app = context;
    return scene_manager_handle_custom_event(app->scene_manager, event);
}

static bool on_back(void* context) {
    SignalSchoolApp* app = context;
    return scene_manager_handle_back_event(app->scene_manager);
}

static void on_tick(void* context) {
    SignalSchoolApp* app = context;
    scene_manager_handle_tick_event(app->scene_manager);
}

static void on_view_event(SsEvent event, void* context) {
    SignalSchoolApp* app = context;
    view_dispatcher_send_custom_event(app->view_dispatcher, event);
}

/* Runs on the radio thread while listening, on the UI thread for examples. */
static void on_decoded(const SsCapture* capture, void* context) {
    signal_school_publish_capture(context, capture);
}

void signal_school_publish_capture(SignalSchoolApp* app, const SsCapture* capture) {
    furi_mutex_acquire(app->latest_mutex, FuriWaitForever);
    app->latest = *capture;
    furi_mutex_release(app->latest_mutex);
    view_dispatcher_send_custom_event(app->view_dispatcher, SsEventCaptured);
}

static void alloc_views(SignalSchoolApp* app) {
    ViewDispatcher* dispatcher = app->view_dispatcher;
    app->widget = widget_alloc();
    view_dispatcher_add_view(dispatcher, SsViewIdWidget, widget_get_view(app->widget));
    app->submenu = submenu_alloc();
    view_dispatcher_add_view(dispatcher, SsViewIdSubmenu, submenu_get_view(app->submenu));
    app->live_view = ss_live_view_alloc(on_view_event, app);
    view_dispatcher_add_view(dispatcher, SsViewIdLive, ss_live_view_get_view(app->live_view));
    app->card_view = ss_card_view_alloc(on_view_event, app);
    view_dispatcher_add_view(dispatcher, SsViewIdCard, ss_card_view_get_view(app->card_view));
}

static void free_views(SignalSchoolApp* app) {
    ViewDispatcher* dispatcher = app->view_dispatcher;
    view_dispatcher_remove_view(dispatcher, SsViewIdCard);
    ss_card_view_free(app->card_view);
    view_dispatcher_remove_view(dispatcher, SsViewIdLive);
    ss_live_view_free(app->live_view);
    view_dispatcher_remove_view(dispatcher, SsViewIdSubmenu);
    submenu_free(app->submenu);
    view_dispatcher_remove_view(dispatcher, SsViewIdWidget);
    widget_free(app->widget);
}

static SignalSchoolApp* signal_school_app_alloc(void) {
    SignalSchoolApp* app = malloc(sizeof(SignalSchoolApp));
    memset(app, 0, sizeof(SignalSchoolApp));
    app->frequency_index = DEFAULT_FREQUENCY_INDEX;
    app->latest_mutex = furi_mutex_alloc(FuriMutexTypeNormal);

    app->gui = furi_record_open(RECORD_GUI);
    app->view_dispatcher = view_dispatcher_alloc();
    app->scene_manager = scene_manager_alloc(&ss_scene_handlers, app);
    view_dispatcher_set_event_callback_context(app->view_dispatcher, app);
    view_dispatcher_set_custom_event_callback(app->view_dispatcher, on_custom_event);
    view_dispatcher_set_navigation_event_callback(app->view_dispatcher, on_back);
    view_dispatcher_set_tick_event_callback(
        app->view_dispatcher, on_tick, furi_ms_to_ticks(TICK_PERIOD_MS));
    view_dispatcher_attach_to_gui(app->view_dispatcher, app->gui, ViewDispatcherTypeFullscreen);
    alloc_views(app);

    app->decoder = ss_decoder_alloc(on_decoded, app);
    app->radio = ss_radio_alloc(app->decoder);
    return app;
}

static void signal_school_app_free(SignalSchoolApp* app) {
    /* The radio goes first: its thread calls into everything below. */
    ss_radio_free(app->radio);
    ss_decoder_free(app->decoder);

    free_views(app);
    scene_manager_free(app->scene_manager);
    view_dispatcher_free(app->view_dispatcher);
    furi_record_close(RECORD_GUI);
    furi_mutex_free(app->latest_mutex);
    free(app);
}

int32_t signal_school_app(void* p) {
    UNUSED(p);
    SignalSchoolApp* app = signal_school_app_alloc();
    scene_manager_next_scene(app->scene_manager, SsScene_live);
    view_dispatcher_run(app->view_dispatcher);
    signal_school_app_free(app);
    return 0;
}
