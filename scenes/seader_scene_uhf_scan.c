#include "../seader_i.h"

void seader_scene_uhf_scan_on_enter(void* context) {
    Seader* seader = context;
    if(seader_uhf_scan_session_begin(seader)) {
        view_dispatcher_switch_to_view(seader->view_dispatcher, SeaderViewUhfScan);
        return;
    }

    popup_reset(seader->popup);
    popup_set_header(seader->popup, "Scan unavailable", 64, 20, AlignCenter, AlignCenter);
    popup_set_text(
        seader->popup,
        seader->read_error[0] ? seader->read_error : "Check UHF and SD card",
        64,
        40,
        AlignCenter,
        AlignCenter);
    view_dispatcher_switch_to_view(seader->view_dispatcher, SeaderViewPopup);
}

bool seader_scene_uhf_scan_on_event(void* context, SceneManagerEvent event) {
    Seader* seader = context;
    if(event.type == SceneManagerEventTypeCustom && event.event == SeaderCustomEventUhfScanExit) {
        scene_manager_previous_scene(seader->scene_manager);
        return true;
    }
    if(event.type == SceneManagerEventTypeCustom &&
       event.event == SeaderCustomEventUhfScanRfFault) {
        seader_uhf_scan_power_cut(seader);
        return true;
    }
    if(event.type == SceneManagerEventTypeBack) {
        if(seader->plugin_uhf_scan && seader->uhf_scan_plugin_ctx) {
            seader->plugin_uhf_scan->request_stop(seader->uhf_scan_plugin_ctx);
            return true;
        }
        scene_manager_previous_scene(seader->scene_manager);
        return true;
    }
    return false;
}

void seader_scene_uhf_scan_on_exit(void* context) {
    Seader* seader = context;
    // Removing the active view stops the dispatcher; hand control to the retained menu first.
    if(!view_dispatcher_check_id(seader->view_dispatcher, SeaderViewUhfScan)) {
        view_dispatcher_switch_to_view(seader->view_dispatcher, SeaderViewMenu);
    }
    seader_uhf_scan_session_end(seader);
}
