#include "../ir_school_i.h"

/* Long OK on the demo remote: a held button sends its frame, then repeat codes. */
#define DEMO_HOLD_REPEATS 3

static void show(IrSchoolApp* app, const char* title, const char* text) {
    const IrsTv* tv = &app->tv;
    IrsTvViewState state = {
        .title = title,
        .stage = tv->stage,
        .is_on = tv->is_on,
        .channel = tv->channel,
        .volume = tv->volume,
        .remote_name = irs_demo_remote_name(app->demo_remote),
        .button_name = irs_tv_button_name(app->demo_button),
    };
    strlcpy(state.text, text, sizeof(state.text));
    irs_tv_view_set_state(app->tv_view, &state);
}

static void show_verdict(IrSchoolApp* app, IrsTvVerdict verdict) {
    IrsTvMessage message;
    irs_tv_message(&app->tv, verdict, &message);
    show(app, message.title, message.text);
}

/* Shows the TV as it is without a new message: the last one stays. */
static void refresh(IrSchoolApp* app) {
    irs_tv_view_set_remote(
        app->tv_view,
        irs_demo_remote_name(app->demo_remote),
        irs_tv_button_name(app->demo_button));
}

static bool is_welcome(IrsTvVerdict verdict) {
    switch(verdict) {
    case IrsTvVerdictPaired:
    case IrsTvVerdictTaught:
    case IrsTvVerdictSkipped:
    case IrsTvVerdictReady:
    case IrsTvVerdictPowerOn:
    case IrsTvVerdictPowerOff:
    case IrsTvVerdictVolume:
    case IrsTvVerdictChannel:
        return true;
    default:
        return false;
    }
}

/* While teaching, the demo remote points at the button the TV asks for, so OK
 * alone walks through all five. */
static void follow_prompt(IrSchoolApp* app) {
    if(app->tv.stage == IrsTvStageTeach) app->demo_button = irs_tv_prompt(&app->tv);
}

/* One press and its repeats. Repeats that change nothing keep the message. */
static void hear(IrSchoolApp* app, const IrsCode* code, bool is_new_press, uint16_t repeats) {
    IrsTvVerdict shown = IrsTvVerdictNone;
    if(is_new_press) {
        shown = irs_tv_hear(&app->tv, code, false);
        ir_school_notify(app, is_welcome(shown) ? IrsNoticeSuccess : IrsNoticeRefused);
    }
    for(uint16_t i = 0; i < repeats; i++) {
        const IrsTvVerdict verdict = irs_tv_hear(&app->tv, code, true);
        if(verdict != IrsTvVerdictNone) shown = verdict;
    }
    if(shown == IrsTvVerdictNone) return;
    follow_prompt(app);
    show_verdict(app, shown);
}

static void hear_latest(IrSchoolApp* app) {
    const IrsLatestPress latest = ir_school_latest_press(app);
    const bool is_new_press = latest.press != app->tv_press;
    if(is_new_press) {
        app->tv_press = latest.press;
        app->tv_repeats = 0;
        app->is_latest_heard = true;
    }
    /* Repeats can arrive in a bunch: one queued event covers all of them. */
    const uint16_t repeats =
        latest.repeat_count > app->tv_repeats ? latest.repeat_count - app->tv_repeats : 0;
    app->tv_repeats += repeats;
    hear(app, &latest.code, is_new_press, repeats);
}

static void press_demo(IrSchoolApp* app, uint16_t repeats) {
    const IrsCode code = irs_demo_remote_press(app->demo_remote, app->demo_button);
    hear(app, &code, true, repeats);
}

static uint8_t step(uint8_t value, uint8_t count, int8_t direction) {
    return (value + count + direction) % count;
}

static void change_remote(IrSchoolApp* app, int8_t direction) {
    app->demo_remote = step(app->demo_remote, IrsDemoRemoteCount, direction);
    refresh(app);
}

static void change_button(IrSchoolApp* app, int8_t direction) {
    app->demo_button = step(app->demo_button, IrsTvButtonCount, direction);
    refresh(app);
}

static void skip_or_change_remote(IrSchoolApp* app) {
    if(app->tv.stage != IrsTvStageTeach) {
        change_remote(app, 1);
        return;
    }
    const IrsTvVerdict verdict = irs_tv_skip(&app->tv);
    follow_prompt(app);
    show_verdict(app, verdict);
}

static void unpair(IrSchoolApp* app) {
    irs_tv_reset(&app->tv);
    app->demo_button = IrsTvButtonPower;
    show_verdict(app, IrsTvVerdictNone);
}

void irs_scene_tv_on_enter(void* context) {
    IrSchoolApp* app = context;
    /* Whatever was heard before this screen is not for the TV. */
    const IrsLatestPress latest = ir_school_latest_press(app);
    app->tv_press = latest.press;
    app->tv_repeats = latest.repeat_count;
    follow_prompt(app);

    if(irs_rx_start(app->rx)) {
        show_verdict(app, IrsTvVerdictNone);
    } else {
        /* The demo remotes work without the receiver, so this is only said. */
        show(app, "IR is busy", "The demo remote still\nworks: OK presses it.");
    }
    view_dispatcher_switch_to_view(app->view_dispatcher, IrsViewIdTv);
}

bool irs_scene_tv_on_event(void* context, SceneManagerEvent event) {
    IrSchoolApp* app = context;
    if(event.type != SceneManagerEventTypeCustom) return false;

    switch(event.event) {
    case IrsEventCaptured:
        if(irs_rx_is_running(app->rx)) hear_latest(app);
        break;
    case IrsEventTvPreviousRemote:
        change_remote(app, -1);
        break;
    case IrsEventTvNextRemote:
        skip_or_change_remote(app);
        break;
    case IrsEventTvPreviousButton:
        change_button(app, -1);
        break;
    case IrsEventTvNextButton:
        change_button(app, 1);
        break;
    case IrsEventTvPress:
        press_demo(app, 0);
        break;
    case IrsEventTvHold:
        press_demo(app, DEMO_HOLD_REPEATS);
        break;
    case IrsEventTvUnpair:
        unpair(app);
        break;
    default:
        return false;
    }
    return true;
}

void irs_scene_tv_on_exit(void* context) {
    IrSchoolApp* app = context;
    irs_rx_stop(app->rx);
}
