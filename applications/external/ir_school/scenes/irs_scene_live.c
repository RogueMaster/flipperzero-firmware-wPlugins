#include "../ir_school_i.h"

static void show_busy(IrSchoolApp* app) {
    widget_reset(app->widget);
    widget_add_string_multiline_element(
        app->widget,
        64,
        32,
        AlignCenter,
        AlignCenter,
        FontSecondary,
        "IR is busy.\nClose other IR apps and\ntry again.");
    view_dispatcher_switch_to_view(app->view_dispatcher, IrsViewIdWidget);
}

static void show_last_heard(IrSchoolApp* app) {
    furi_mutex_acquire(app->latest_mutex, FuriWaitForever);
    irs_live_view_set_last(app->live_view, app->is_latest_heard ? &app->latest : NULL);
    furi_mutex_release(app->latest_mutex);
}

static void open_card(IrSchoolApp* app) {
    irs_card_view_show_summary(app->card_view);
    scene_manager_next_scene(app->scene_manager, IrsScene_card);
}

void irs_scene_live_on_enter(void* context) {
    IrSchoolApp* app = context;
    /* Presses already seen were shown on the card; only a new one opens it again.
     * Taken before the receiver starts, so a press in between still counts as new. */
    app->live_press = ir_school_latest_press(app).press;
    /* Still running when coming back from the card, which wanted the next press too. */
    if(!irs_rx_start(app->rx)) {
        show_busy(app);
        return;
    }
    show_last_heard(app);
    view_dispatcher_switch_to_view(app->view_dispatcher, IrsViewIdLive);
}

static void on_captured(IrSchoolApp* app) {
    const uint32_t press = ir_school_latest_press(app).press;
    if(press == app->live_press) return;
    app->live_press = press;
    app->is_latest_heard = true;
    ir_school_notify(app, IrsNoticeHeard);
    open_card(app);
}

bool irs_scene_live_on_event(void* context, SceneManagerEvent event) {
    IrSchoolApp* app = context;
    if(event.type != SceneManagerEventTypeCustom) return false;

    switch(event.event) {
    case IrsEventCaptured:
        if(irs_rx_is_running(app->rx)) on_captured(app);
        return true;
    case IrsEventOpenCard:
        open_card(app);
        return true;
    default:
        return false;
    }
}

/* The receiver keeps running: the card scene wants the next press too. The menu
 * behind this scene stops it. */
void irs_scene_live_on_exit(void* context) {
    IrSchoolApp* app = context;
    widget_reset(app->widget);
}
