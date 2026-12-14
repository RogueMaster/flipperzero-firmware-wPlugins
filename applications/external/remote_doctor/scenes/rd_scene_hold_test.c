#include "../remote_doctor_i.h"

#define TEXT_MAX 28

static void add_prompt(RdReport* report, uint16_t progress_frames) {
    rd_report_add(report, "Hold one button for", NULL);
    rd_report_add(report, "3 seconds, aimed at me.", NULL);
    if(progress_frames == 0) return;
    char line[TEXT_MAX];
    snprintf(line, sizeof(line), "Heard %u frames...", (unsigned)progress_frames);
    rd_report_add(report, line, NULL);
}

static void add_result(RdReport* report, const RdHoldResult* hold) {
    char lines[RD_HOLD_LINES_MAX][RD_HOLD_LINE_TEXT_MAX];
    const uint8_t count = rd_hold_format_lines(hold, lines);
    for(uint8_t i = 0; i < count; i++)
        rd_report_add(report, lines[i], NULL);
}

static void show(RemoteDoctorApp* app, uint16_t progress_frames) {
    RdReport report;
    rd_report_start(&report, "Hold test", true);
    if(app->has_hold) {
        add_result(&report, &app->hold);
    } else {
        add_prompt(&report, progress_frames);
    }
    rd_report_view_set(app->report_view, &report, false);
}

void rd_scene_hold_test_on_enter(void* context) {
    RemoteDoctorApp* app = context;
    const uint32_t entry = scene_manager_get_scene_state(app->scene_manager, RdScene_hold_test);
    scene_manager_set_scene_state(app->scene_manager, RdScene_hold_test, RdTestEntryContinue);
    if(entry == RdTestEntryFresh) {
        remote_doctor_use_source(app, RdSourceLive);
        memset(&app->hold, 0, sizeof(app->hold));
        app->has_hold = false;
    }
    if(app->source == RdSourceLive && !remote_doctor_start_listening(app)) return;
    show(app, 0);
    view_dispatcher_switch_to_view(app->view_dispatcher, RdViewIdReport);
}

/* A new whole signal replaces the last result, so a hold can be tried again. */
static void on_heard(RemoteDoctorApp* app) {
    if(app->source != RdSourceLive) return;
    if(remote_doctor_take_new_signal(app)) {
        rd_hold_measure(&app->heard, &app->hold);
        app->has_hold = true;
        remote_doctor_blink(app, app->hold.garbled_frames == app->hold.frames);
        show(app, 0);
    } else if(!app->has_hold) {
        show(app, remote_doctor_progress_frames(app));
    }
}

bool rd_scene_hold_test_on_event(void* context, SceneManagerEvent event) {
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
void rd_scene_hold_test_on_exit(void* context) {
    RemoteDoctorApp* app = context;
    widget_reset(app->widget);
}
