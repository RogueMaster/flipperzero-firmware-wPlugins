#include "../signal_school_i.h"

#define HINT_DELAY_MS 5000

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
    ss_live_view_set_frequency(app->live_view, frequency_hz);
    ss_live_view_set_message(app->live_view, "Listening. Press a button\non a remote.");
    view_dispatcher_switch_to_view(app->view_dispatcher, SsViewIdLive);
}

static void change_frequency(SignalSchoolApp* app, int8_t step) {
    const uint8_t count = COUNT_OF(frequencies_hz);
    app->frequency_index = (app->frequency_index + count + step) % count;
    start_listening(app);
}

static void watch_for_unrecognized(SignalSchoolApp* app, float rssi_dbm, uint32_t now_ms) {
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
        ss_live_view_set_message(
            app->live_view, "Hold the remote close,\ncheck the frequency.");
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
