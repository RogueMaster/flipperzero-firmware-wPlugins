#include "../remote_doctor_i.h"

#include "../core/rd_verdict.h"

void rd_scene_verdict_on_enter(void* context) {
    RemoteDoctorApp* app = context;
    /* Nothing is counted here; the test scene restarts listening on return. */
    rd_rx_stop(app->rx);

    RdVerdict verdict;
    rd_verdict_judge(
        app->buttons.presses ? &app->buttons : NULL, app->has_hold ? &app->hold : NULL, &verdict);
    RdReport report;
    rd_report_start(&report, rd_verdict_title(verdict.kind), false);
    for(uint8_t i = 0; i < verdict.reason_count; i++)
        rd_report_add(&report, verdict.reasons[i], NULL);
    if(app->source == RdSourceDemo) rd_report_add(&report, "(made-up demo signals)", NULL);
    rd_report_view_set(app->report_view, &report, false);
    view_dispatcher_switch_to_view(app->view_dispatcher, RdViewIdReport);
}

bool rd_scene_verdict_on_event(void* context, SceneManagerEvent event) {
    UNUSED(context);
    UNUSED(event);
    return false;
}

void rd_scene_verdict_on_exit(void* context) {
    UNUSED(context);
}
