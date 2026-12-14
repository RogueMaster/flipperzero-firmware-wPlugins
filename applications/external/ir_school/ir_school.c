#include "ir_school_i.h"

#include <notification/notification_messages.h>

static const NotificationSequence notice_heard = {
    &message_vibro_on,
    &message_blue_255,
    &message_delay_50,
    &message_vibro_off,
    &message_delay_50,
    &message_blue_0,
    NULL,
};
static const NotificationSequence notice_success = {
    &message_vibro_on,
    &message_green_255,
    &message_delay_50,
    &message_vibro_off,
    &message_delay_250,
    &message_green_0,
    NULL,
};
static const NotificationSequence notice_refused = {
    &message_vibro_on,
    &message_red_255,
    &message_delay_50,
    &message_vibro_off,
    &message_delay_100,
    &message_vibro_on,
    &message_delay_50,
    &message_vibro_off,
    &message_delay_100,
    &message_red_0,
    NULL,
};

static bool on_custom_event(void* context, uint32_t event) {
    IrSchoolApp* app = context;
    /* Cleared before the scene reads latest, so a later change queues a new event. */
    if(event == IrsEventCaptured) atomic_store(&app->is_capture_event_queued, false);
    return scene_manager_handle_custom_event(app->scene_manager, event);
}

static bool on_back(void* context) {
    IrSchoolApp* app = context;
    return scene_manager_handle_back_event(app->scene_manager);
}

static void on_view_event(IrsEvent event, void* context) {
    IrSchoolApp* app = context;
    view_dispatcher_send_custom_event(app->view_dispatcher, event);
}

static void store_latest(IrSchoolApp* app, const IrsCapture* capture, IrsDecoderEvent event) {
    furi_mutex_acquire(app->latest_mutex, FuriWaitForever);
    if(event == IrsDecoderEventRepeat) {
        app->latest.repeat_count = capture->repeat_count;
    } else {
        app->latest = *capture;
    }
    if(event == IrsDecoderEventPress) app->latest_press++;
    furi_mutex_release(app->latest_mutex);
}

/* Runs on the receiver thread while listening, on the UI thread for examples.
 * Repeats come every 110 ms while a button is held; one queued event covers any
 * number of them, so the receiver thread never waits on a full queue. */
static void on_decoded(const IrsCapture* capture, IrsDecoderEvent event, void* context) {
    IrSchoolApp* app = context;
    store_latest(app, capture, event);
    if(!atomic_exchange(&app->is_capture_event_queued, true))
        view_dispatcher_send_custom_event(app->view_dispatcher, IrsEventCaptured);
}

IrsLatestPress ir_school_latest_press(IrSchoolApp* app) {
    IrsLatestPress latest;
    furi_mutex_acquire(app->latest_mutex, FuriWaitForever);
    latest.press = app->latest_press;
    latest.repeat_count = app->latest.repeat_count;
    latest.code = irs_code_from_capture(&app->latest);
    furi_mutex_release(app->latest_mutex);
    return latest;
}

void ir_school_notify(IrSchoolApp* app, IrsNotice notice) {
    static const NotificationSequence* const sequences[] = {
        [IrsNoticeHeard] = &notice_heard,
        [IrsNoticeSuccess] = &notice_success,
        [IrsNoticeRefused] = &notice_refused,
    };
    notification_message(app->notifications, sequences[notice]);
}

static void alloc_views(IrSchoolApp* app) {
    ViewDispatcher* dispatcher = app->view_dispatcher;
    app->widget = widget_alloc();
    view_dispatcher_add_view(dispatcher, IrsViewIdWidget, widget_get_view(app->widget));
    app->submenu = submenu_alloc();
    view_dispatcher_add_view(dispatcher, IrsViewIdSubmenu, submenu_get_view(app->submenu));
    app->live_view = irs_live_view_alloc(on_view_event, app);
    view_dispatcher_add_view(dispatcher, IrsViewIdLive, irs_live_view_get_view(app->live_view));
    app->card_view = irs_card_view_alloc(on_view_event, app);
    view_dispatcher_add_view(dispatcher, IrsViewIdCard, irs_card_view_get_view(app->card_view));
    app->tv_view = irs_tv_view_alloc(on_view_event, app);
    view_dispatcher_add_view(dispatcher, IrsViewIdTv, irs_tv_view_get_view(app->tv_view));
}

static void free_views(IrSchoolApp* app) {
    ViewDispatcher* dispatcher = app->view_dispatcher;
    view_dispatcher_remove_view(dispatcher, IrsViewIdTv);
    irs_tv_view_free(app->tv_view);
    view_dispatcher_remove_view(dispatcher, IrsViewIdCard);
    irs_card_view_free(app->card_view);
    view_dispatcher_remove_view(dispatcher, IrsViewIdLive);
    irs_live_view_free(app->live_view);
    view_dispatcher_remove_view(dispatcher, IrsViewIdSubmenu);
    submenu_free(app->submenu);
    view_dispatcher_remove_view(dispatcher, IrsViewIdWidget);
    widget_free(app->widget);
}

static IrSchoolApp* ir_school_app_alloc(void) {
    IrSchoolApp* app = malloc(sizeof(IrSchoolApp));
    memset(app, 0, sizeof(IrSchoolApp));
    app->latest_mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    irs_tv_reset(&app->tv);

    app->gui = furi_record_open(RECORD_GUI);
    app->notifications = furi_record_open(RECORD_NOTIFICATION);
    app->view_dispatcher = view_dispatcher_alloc();
    app->scene_manager = scene_manager_alloc(&irs_scene_handlers, app);
    view_dispatcher_set_event_callback_context(app->view_dispatcher, app);
    view_dispatcher_set_custom_event_callback(app->view_dispatcher, on_custom_event);
    view_dispatcher_set_navigation_event_callback(app->view_dispatcher, on_back);
    view_dispatcher_attach_to_gui(app->view_dispatcher, app->gui, ViewDispatcherTypeFullscreen);
    alloc_views(app);

    app->decoder = irs_decoder_alloc(on_decoded, app);
    app->rx = irs_rx_alloc(app->decoder);
    return app;
}

static void ir_school_app_free(IrSchoolApp* app) {
    /* The receiver goes first: its thread calls into everything below. */
    irs_rx_free(app->rx);
    irs_decoder_free(app->decoder);

    free_views(app);
    scene_manager_free(app->scene_manager);
    view_dispatcher_free(app->view_dispatcher);
    furi_record_close(RECORD_NOTIFICATION);
    furi_record_close(RECORD_GUI);
    furi_mutex_free(app->latest_mutex);
    free(app);
}

int32_t ir_school_app(void* p) {
    UNUSED(p);
    IrSchoolApp* app = ir_school_app_alloc();
    scene_manager_next_scene(app->scene_manager, IrsScene_menu);
    view_dispatcher_run(app->view_dispatcher);
    ir_school_app_free(app);
    return 0;
}
