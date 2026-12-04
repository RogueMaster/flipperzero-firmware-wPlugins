#include "../signal_school_i.h"

#define HINT_DELAY_MS 5000
#define LATEST_MAX    48
#define MESSAGE_MAX   80

static const uint32_t frequencies_hz[] = {315000000, 433920000, 868350000};

static void show_radio_error(SignalSchoolApp* app) {
    widget_reset(app->widget);
    widget_add_string_multiline_element(
        app->widget,
        64,
        32,
        AlignCenter,
        AlignCenter,
        FontSecondary,
        "The Sub-GHz radio is not\navailable right now.");
    view_dispatcher_switch_to_view(app->view_dispatcher, SsViewIdWidget);
}

static void describe_latest(SignalSchoolApp* app, char* out, size_t out_size) {
    furi_mutex_acquire(app->latest_mutex, FuriWaitForever);
    const SsCapture* latest = &app->latest;
    if(latest->bit_count) {
        snprintf(out, out_size, "Last: %s, %u bits", latest->protocol, latest->reported_bits);
    } else {
        snprintf(out, out_size, "Last: %s", latest->protocol);
    }
    furi_mutex_release(app->latest_mutex);
}

/* What was heard last takes the first line, leaving one for the advice. */
static void show_message(SignalSchoolApp* app, const char* alone, const char* after_latest) {
    if(!app->latest_is_heard) {
        ss_live_view_set_message(app->live_view, alone);
        return;
    }
    char latest[LATEST_MAX];
    char message[MESSAGE_MAX];
    describe_latest(app, latest, sizeof(latest));
    snprintf(message, sizeof(message), "%s\n%s", latest, after_latest);
    ss_live_view_set_message(app->live_view, message);
}

static void start_listening(SignalSchoolApp* app) {
    const uint32_t frequency_hz = frequencies_hz[app->frequency_index];
    if(!ss_radio_start(app->radio, frequency_hz)) {
        show_radio_error(app);
        return;
    }
    app->listening_since_ms = furi_get_tick();
    /* A button still held from the previous screen was already explained there. */
    ss_burst_reset(&app->burst);
    ss_burst_decoded(&app->burst, app->listening_since_ms);
    app->frames_seen = ss_decoder_get_frame_count(app->decoder);
    ss_live_view_set_frequency(app->live_view, frequency_hz);
    show_message(app, "Listening. Press a button\non a remote.", "Listening.");
    view_dispatcher_switch_to_view(app->view_dispatcher, SsViewIdLive);
}

static void change_frequency(SignalSchoolApp* app, int8_t step) {
    const uint8_t count = COUNT_OF(frequencies_hz);
    app->frequency_index = (app->frequency_index + count + step) % count;
    start_listening(app);
}

/* Repeats of a known signal make no new capture, but they do explain a burst. */
static void note_decoded_frames(SignalSchoolApp* app, uint32_t now_ms) {
    const uint32_t frame_count = ss_decoder_get_frame_count(app->decoder);
    if(frame_count == app->frames_seen) return;
    app->frames_seen = frame_count;
    ss_burst_decoded(&app->burst, now_ms);
}

static void watch_for_unrecognized(SignalSchoolApp* app, float rssi_dbm, uint32_t now_ms) {
    note_decoded_frames(app, now_ms);
    switch(ss_burst_update(&app->burst, rssi_dbm, now_ms)) {
    case SsBurstSnapshot:
        ss_decoder_snapshot(app->decoder, &app->burst_snapshot);
        break;
    case SsBurstUnrecognized:
        signal_school_publish_capture(app, &app->burst_snapshot);
        break;
    default:
        break;
    }
}

static void update_reception(SignalSchoolApp* app) {
    if(!ss_radio_is_running(app->radio)) return;
    const uint32_t now_ms = furi_get_tick();
    const float rssi_dbm = ss_radio_get_rssi(app->radio);
    ss_live_view_set_rssi(app->live_view, rssi_dbm);
    watch_for_unrecognized(app, rssi_dbm, now_ms);
    if(now_ms - app->listening_since_ms > HINT_DELAY_MS)
        show_message(
            app, "Hold the remote close,\ncheck the frequency.", "Hold the remote close.");
}

void ss_scene_live_on_enter(void* context) {
    start_listening(context);
}

bool ss_scene_live_on_event(void* context, SceneManagerEvent event) {
    SignalSchoolApp* app = context;
    if(event.type == SceneManagerEventTypeTick) {
        update_reception(app);
        return true;
    }
    if(event.type != SceneManagerEventTypeCustom) return false;

    switch(event.event) {
    case SsEventCaptured:
        app->latest_is_heard = true;
        ss_card_view_show_summary(app->card_view);
        scene_manager_next_scene(app->scene_manager, SsScene_card);
        return true;
    case SsEventFrequencyPrevious:
        change_frequency(app, -1);
        return true;
    case SsEventFrequencyNext:
        change_frequency(app, 1);
        return true;
    case SsEventOpenMenu:
        scene_manager_next_scene(app->scene_manager, SsScene_menu);
        return true;
    default:
        return false;
    }
}

/* The radio keeps running: the card scene wants the next press too. */
void ss_scene_live_on_exit(void* context) {
    SignalSchoolApp* app = context;
    widget_reset(app->widget);
}
