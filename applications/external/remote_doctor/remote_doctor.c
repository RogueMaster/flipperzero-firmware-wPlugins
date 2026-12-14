#include "remote_doctor_i.h"

#include <notification/notification_messages.h>

static const NotificationSequence blink_heard = {
    &message_blue_255,
    &message_delay_50,
    &message_blue_0,
    NULL,
};
static const NotificationSequence blink_garbled = {
    &message_red_255,
    &message_delay_100,
    &message_red_0,
    NULL,
};

static bool on_custom_event(void* context, uint32_t event) {
    RemoteDoctorApp* app = context;
    /* Cleared before the scene reads latest, so a later change queues a new event. */
    if(event == RdEventHeard) atomic_store(&app->is_heard_event_queued, false);
    return scene_manager_handle_custom_event(app->scene_manager, event);
}

static bool on_back(void* context) {
    RemoteDoctorApp* app = context;
    return scene_manager_handle_back_event(app->scene_manager);
}

static void on_view_event(RdEvent event, void* context) {
    RemoteDoctorApp* app = context;
    view_dispatcher_send_custom_event(app->view_dispatcher, event);
}

static void store_latest(RemoteDoctorApp* app, const RdSignal* signal, RdDecoderEvent event) {
    furi_mutex_acquire(app->latest_mutex, FuriWaitForever);
    if(event == RdDecoderEventSignal) {
        app->latest = *signal;
        app->latest_number++;
        app->progress_frames = 0;
    } else {
        app->progress_frames = signal->decoded_frames;
    }
    furi_mutex_release(app->latest_mutex);
}

/* Runs on the receiver thread while listening. A held button decodes a frame
 * every 45 to 110 ms; one queued event covers any number of them, so the
 * receiver thread never waits on a full queue. */
static void on_decoded(const RdSignal* signal, RdDecoderEvent event, void* context) {
    RemoteDoctorApp* app = context;
    store_latest(app, signal, event);
    if(atomic_load(&app->is_feeding_demo)) return;
    if(!atomic_exchange(&app->is_heard_event_queued, true))
        view_dispatcher_send_custom_event(app->view_dispatcher, RdEventHeard);
}

uint32_t remote_doctor_latest_number(RemoteDoctorApp* app) {
    furi_mutex_acquire(app->latest_mutex, FuriWaitForever);
    const uint32_t number = app->latest_number;
    furi_mutex_release(app->latest_mutex);
    return number;
}

void remote_doctor_copy_latest(RemoteDoctorApp* app, RdSignal* signal) {
    furi_mutex_acquire(app->latest_mutex, FuriWaitForever);
    *signal = app->latest;
    furi_mutex_release(app->latest_mutex);
}

uint16_t remote_doctor_progress_frames(RemoteDoctorApp* app) {
    furi_mutex_acquire(app->latest_mutex, FuriWaitForever);
    const uint16_t frames = app->progress_frames;
    furi_mutex_release(app->latest_mutex);
    return frames;
}

static void clear_tests(RemoteDoctorApp* app) {
    rd_buttons_reset(&app->buttons);
    memset(&app->hold, 0, sizeof(app->hold));
    app->has_hold = false;
}

void remote_doctor_use_source(RemoteDoctorApp* app, RdSource source) {
    if(app->source == source) return;
    clear_tests(app);
    app->source = source;
}

/* The receiver must be stopped: the decoder takes one feeder at a time. The
 * decoder calls on_decoded on this thread, which leaves the signal in latest. */
static void play_sample(RemoteDoctorApp* app, const RdSample* sample) {
    rd_decoder_feed_sample(app->decoder, sample);
}

void remote_doctor_run_demo(RemoteDoctorApp* app, RdDemoRemoteId remote_id) {
    const RdDemoRemote* remote = rd_demo_remote_get(remote_id);
    rd_rx_stop(app->rx);
    clear_tests(app);
    app->source = RdSourceDemo;
    atomic_store(&app->is_feeding_demo, true);
    for(uint8_t i = 0; i < remote->press_count; i++) {
        play_sample(app, &remote->presses[i]);
        rd_buttons_add(&app->buttons, &app->latest);
    }
    play_sample(app, &remote->hold);
    rd_hold_measure(&app->latest, &app->hold);
    app->has_hold = true;
    atomic_store(&app->is_feeding_demo, false);
    app->seen_number = remote_doctor_latest_number(app);
}

bool remote_doctor_start_listening(RemoteDoctorApp* app) {
    /* Signals heard before this one were counted already, or belong to no test. */
    app->seen_number = remote_doctor_latest_number(app);
    if(rd_rx_start(app->rx)) return true;
    widget_reset(app->widget);
    widget_add_string_multiline_element(
        app->widget,
        64,
        32,
        AlignCenter,
        AlignCenter,
        FontSecondary,
        "IR is busy.\nClose other IR apps and\ntry again.");
    view_dispatcher_switch_to_view(app->view_dispatcher, RdViewIdWidget);
    return false;
}

/* True once, for each whole signal the receiver delivered since the last call;
 * the signal is then in app->heard. */
bool remote_doctor_take_new_signal(RemoteDoctorApp* app) {
    const uint32_t number = remote_doctor_latest_number(app);
    if(number == app->seen_number) return false;
    app->seen_number = number;
    remote_doctor_copy_latest(app, &app->heard);
    return true;
}

void remote_doctor_blink(RemoteDoctorApp* app, bool is_garbled) {
    notification_message(app->notifications, is_garbled ? &blink_garbled : &blink_heard);
}

static void alloc_views(RemoteDoctorApp* app) {
    ViewDispatcher* dispatcher = app->view_dispatcher;
    app->widget = widget_alloc();
    view_dispatcher_add_view(dispatcher, RdViewIdWidget, widget_get_view(app->widget));
    app->submenu = submenu_alloc();
    view_dispatcher_add_view(dispatcher, RdViewIdSubmenu, submenu_get_view(app->submenu));
    app->report_view = rd_report_view_alloc(on_view_event, app);
    view_dispatcher_add_view(
        dispatcher, RdViewIdReport, rd_report_view_get_view(app->report_view));
}

static void free_views(RemoteDoctorApp* app) {
    ViewDispatcher* dispatcher = app->view_dispatcher;
    view_dispatcher_remove_view(dispatcher, RdViewIdReport);
    rd_report_view_free(app->report_view);
    view_dispatcher_remove_view(dispatcher, RdViewIdSubmenu);
    submenu_free(app->submenu);
    view_dispatcher_remove_view(dispatcher, RdViewIdWidget);
    widget_free(app->widget);
}

static RemoteDoctorApp* remote_doctor_app_alloc(void) {
    RemoteDoctorApp* app = malloc(sizeof(RemoteDoctorApp));
    memset(app, 0, sizeof(RemoteDoctorApp));
    app->latest_mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    clear_tests(app);

    app->gui = furi_record_open(RECORD_GUI);
    app->notifications = furi_record_open(RECORD_NOTIFICATION);
    app->view_dispatcher = view_dispatcher_alloc();
    app->scene_manager = scene_manager_alloc(&rd_scene_handlers, app);
    view_dispatcher_set_event_callback_context(app->view_dispatcher, app);
    view_dispatcher_set_custom_event_callback(app->view_dispatcher, on_custom_event);
    view_dispatcher_set_navigation_event_callback(app->view_dispatcher, on_back);
    view_dispatcher_attach_to_gui(app->view_dispatcher, app->gui, ViewDispatcherTypeFullscreen);
    alloc_views(app);

    app->decoder = rd_decoder_alloc(on_decoded, app);
    app->rx = rd_rx_alloc(app->decoder);
    return app;
}

static void remote_doctor_app_free(RemoteDoctorApp* app) {
    /* The receiver goes first: its thread calls into everything below. */
    rd_rx_free(app->rx);
    rd_decoder_free(app->decoder);

    free_views(app);
    scene_manager_free(app->scene_manager);
    view_dispatcher_free(app->view_dispatcher);
    furi_record_close(RECORD_NOTIFICATION);
    furi_record_close(RECORD_GUI);
    furi_mutex_free(app->latest_mutex);
    free(app);
}

int32_t remote_doctor_app(void* p) {
    UNUSED(p);
    RemoteDoctorApp* app = remote_doctor_app_alloc();
    scene_manager_next_scene(app->scene_manager, RdScene_menu);
    view_dispatcher_run(app->view_dispatcher);
    remote_doctor_app_free(app);
    return 0;
}
