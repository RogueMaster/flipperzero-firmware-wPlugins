#include "../signal_school_i.h"

#define DOOR_OPEN_MS 3000

static void show_verdict(SignalSchoolApp* app, SsVerdict verdict, SsKind kind, bool is_replay) {
    const SsReceiverMessage message = ss_receiver_message(verdict, kind, is_replay);
    const SsReceiverViewState state = {
        .title = message.title,
        .text = message.text,
        .is_door_open = verdict == SsVerdictOpened,
        .is_paired = app->receiver.is_paired,
        .is_demo = app->receiver_uses_demo,
    };
    ss_receiver_view_set_state(app->receiver_view, &state);
    app->is_door_open = state.is_door_open;
    app->door_opened_ms = furi_get_tick();
}

static void announce(SignalSchoolApp* app, SsVerdict verdict) {
    const bool is_good = verdict == SsVerdictOpened || verdict == SsVerdictPaired;
    signal_school_notify(app, is_good ? SsNoticeSuccess : SsNoticeRefused);
}

static void unpair(SignalSchoolApp* app) {
    ss_receiver_reset(&app->receiver);
    app->receiver_uses_demo = false;
    show_verdict(app, SsVerdictWaiting, SsKindUnknown, false);
}

static void hear(SignalSchoolApp* app, const SsCode* code) {
    const SsVerdict verdict = ss_receiver_hear(&app->receiver, code);
    show_verdict(app, verdict, code->kind, false);
    announce(app, verdict);
}

static void hear_latest_capture(SignalSchoolApp* app) {
    furi_mutex_acquire(app->latest_mutex, FuriWaitForever);
    const SsCode code = ss_code_from_capture(&app->latest);
    furi_mutex_release(app->latest_mutex);
    app->latest_is_heard = true;
    hear(app, &code);
}

static void press_demo_remote(SignalSchoolApp* app) {
    const SsCode code = ss_demo_remote_press(app->demo_remote, app->demo_presses++);
    hear(app, &code);
}

static void pair_demo_remote(SignalSchoolApp* app, SsDemoRemote remote) {
    app->demo_remote = remote;
    app->receiver_uses_demo = true;
    press_demo_remote(app);
}

static void play_copy(SignalSchoolApp* app) {
    if(!app->receiver.is_paired) return;
    const SsVerdict verdict = ss_receiver_replay(&app->receiver);
    show_verdict(app, verdict, app->receiver.paired.kind, true);
    announce(app, verdict);
}

void ss_scene_receiver_on_enter(void* context) {
    SignalSchoolApp* app = context;
    const uint32_t frequency_hz = signal_school_frequency_hz(app);
    /* The made-up remotes work without the radio, so a failure is only shown. */
    const bool is_listening = ss_radio_start(app->radio, frequency_hz);
    ss_receiver_view_set_frequency(app->receiver_view, is_listening ? frequency_hz : 0);
    unpair(app);
    view_dispatcher_switch_to_view(app->view_dispatcher, SsViewIdReceiver);
}

static void close_door_when_due(SignalSchoolApp* app) {
    if(!app->is_door_open || furi_get_tick() - app->door_opened_ms < DOOR_OPEN_MS) return;
    app->is_door_open = false;
    ss_receiver_view_close_door(app->receiver_view);
}

bool ss_scene_receiver_on_event(void* context, SceneManagerEvent event) {
    SignalSchoolApp* app = context;
    if(event.type == SceneManagerEventTypeTick) {
        close_door_when_due(app);
        return true;
    }
    if(event.type != SceneManagerEventTypeCustom) return false;

    switch(event.event) {
    case SsEventCaptured:
        hear_latest_capture(app);
        return true;
    case SsEventReceiverLeft:
        if(app->receiver.is_paired) {
            unpair(app);
        } else {
            pair_demo_remote(app, SsDemoLight);
        }
        return true;
    case SsEventReceiverRight:
        if(!app->receiver.is_paired) {
            pair_demo_remote(app, SsDemoGate);
        } else if(app->receiver_uses_demo) {
            press_demo_remote(app);
        }
        return true;
    case SsEventReceiverCopy:
        play_copy(app);
        return true;
    default:
        return false;
    }
}

/* The menu scene behind this one stops the radio. */
void ss_scene_receiver_on_exit(void* context) {
    UNUSED(context);
}
