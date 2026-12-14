#include "../remote_doctor_i.h"

#define TEXT_MAX 28

static void add_garbled_line(RdReport* report, const RdButtonTest* buttons) {
    if(buttons->garbled_presses == 0) return;
    char line[TEXT_MAX];
    snprintf(
        line,
        sizeof(line),
        "! %u press%s garbled",
        (unsigned)buttons->garbled_presses,
        buttons->garbled_presses == 1 ? "" : "es");
    rd_report_add(report, line, NULL);
}

static void add_code_lines(RdReport* report, const RdButtonTest* buttons) {
    char label[RD_CODE_LABEL_MAX];
    char count[RD_REPORT_COUNT_MAX];
    for(uint8_t i = 0; i < buttons->code_count; i++) {
        rd_buttons_format_code(&buttons->codes[i], label, sizeof(label));
        snprintf(count, sizeof(count), "x%u", (unsigned)buttons->codes[i].press_count);
        rd_report_add(report, label, count);
    }
    if(buttons->hidden_count == 0) return;
    snprintf(label, sizeof(label), "+%u more", (unsigned)buttons->hidden_count);
    rd_report_add(report, label, NULL);
}

static void show(RemoteDoctorApp* app, bool keep_scroll) {
    const RdButtonTest* buttons = &app->buttons;
    const uint16_t distinct = rd_buttons_distinct(buttons);
    char title[TEXT_MAX];
    snprintf(
        title, sizeof(title), "%u button%s heard", (unsigned)distinct, distinct == 1 ? "" : "s");
    RdReport report;
    rd_report_start(&report, title, true);
    if(buttons->presses == 0) {
        rd_report_add(&report, "Press each button once,", NULL);
        rd_report_add(&report, "aimed at me.", NULL);
    }
    add_garbled_line(&report, buttons);
    add_code_lines(&report, buttons);
    rd_report_view_set(app->report_view, &report, keep_scroll);
}

void rd_scene_button_test_on_enter(void* context) {
    RemoteDoctorApp* app = context;
    const uint32_t entry = scene_manager_get_scene_state(app->scene_manager, RdScene_button_test);
    scene_manager_set_scene_state(app->scene_manager, RdScene_button_test, RdTestEntryContinue);
    if(entry == RdTestEntryFresh) {
        remote_doctor_use_source(app, RdSourceLive);
        rd_buttons_reset(&app->buttons);
    }
    if(app->source == RdSourceLive && !remote_doctor_start_listening(app)) return;
    show(app, false);
    view_dispatcher_switch_to_view(app->view_dispatcher, RdViewIdReport);
}

static void on_heard(RemoteDoctorApp* app) {
    if(app->source != RdSourceLive || !remote_doctor_take_new_signal(app)) return;
    const RdPressKind kind = rd_buttons_add(&app->buttons, &app->heard);
    if(kind == RdPressIgnored) return;
    remote_doctor_blink(app, kind == RdPressGarbled);
    show(app, true);
}

bool rd_scene_button_test_on_event(void* context, SceneManagerEvent event) {
    RemoteDoctorApp* app = context;
    if(event.type != SceneManagerEventTypeCustom) return false;
    switch(event.event) {
    case RdEventHeard:
        on_heard(app);
        return true;
    case RdEventOpenVerdict:
        scene_manager_next_scene(app->scene_manager, RdScene_verdict);
        return true;
    default:
        return false;
    }
}

/* The menu or the verdict behind this scene stops the receiver. */
void rd_scene_button_test_on_exit(void* context) {
    RemoteDoctorApp* app = context;
    widget_reset(app->widget);
}
