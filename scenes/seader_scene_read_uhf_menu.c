#include "../seader_i.h"

enum SubmenuIndex {
    SubmenuIndexSio,
    SubmenuIndexEpc,
    SubmenuIndexTid,
    SubmenuIndexRelock,
    SubmenuIndexNoModule,
    // offered only while there is no SAM, when this menu is all the app can do
    SubmenuIndexScan,
    SubmenuIndexSettings,
    SubmenuIndexSaved,
};

static bool seader_scene_read_uhf_menu_sam_has_keys(const Seader* seader) {
    return seader_uhf_snmp_probe_can_attempt_sio(&seader->snmp_probe);
}

static void seader_scene_read_uhf_menu_submenu_callback(void* context, uint32_t index) {
    Seader* seader = context;
    view_dispatcher_send_custom_event(seader->view_dispatcher, index);
}

void seader_scene_read_uhf_menu_on_enter(void* context) {
    Seader* seader = context;
    Submenu* submenu = seader_get_submenu(seader);

    seader->uhf_read_mode = SeaderUhfReadModeNone;
    const bool no_sam = !seader->sam_present;
    // The menu only probes availability. Reacquire when a read actually starts.
    bool module_present = seader->uhf_present;
    if(!seader->uhf_probed) {
        module_present = seader_uhf_session_begin(seader);
        if(module_present) seader_uhf_session_end(seader);
    }

    submenu_reset(submenu);
    if(module_present) {
        if(!no_sam) {
            submenu_add_item(
                submenu,
                seader_scene_read_uhf_menu_sam_has_keys(seader) ? "Read SIO" :
                                                                  seader_label_no_uhf_config,
                SubmenuIndexSio,
                seader_scene_read_uhf_menu_submenu_callback,
                seader);
        }
        submenu_add_item(
            submenu,
            "Read EPC",
            SubmenuIndexEpc,
            seader_scene_read_uhf_menu_submenu_callback,
            seader);
        submenu_add_item(
            submenu,
            "Read TID",
            SubmenuIndexTid,
            seader_scene_read_uhf_menu_submenu_callback,
            seader);
        if(no_sam) {
            submenu_add_item(
                submenu,
                "Scan UHF",
                SubmenuIndexScan,
                seader_scene_read_uhf_menu_submenu_callback,
                seader);
            submenu_add_item(
                submenu,
                "UHF Settings",
                SubmenuIndexSettings,
                seader_scene_read_uhf_menu_submenu_callback,
                seader);
            submenu_add_item(
                submenu,
                seader_label_saved,
                SubmenuIndexSaved,
                seader_scene_read_uhf_menu_submenu_callback,
                seader);
        } else if(seader_scene_read_uhf_menu_sam_has_keys(seader)) {
            submenu_add_item(
                submenu,
                seader_label_retry_relock,
                SubmenuIndexRelock,
                seader_scene_read_uhf_menu_submenu_callback,
                seader);
        }
        submenu_set_selected_item(
            submenu,
            seader->uhf_relock_warning && seader->uhf_relock_target_len ?
                SubmenuIndexRelock :
                scene_manager_get_scene_state(seader->scene_manager, SeaderSceneReadUhfMenu));
    } else {
        submenu_add_item(
            submenu,
            "UHF unavailable",
            SubmenuIndexNoModule,
            seader_scene_read_uhf_menu_submenu_callback,
            seader);
    }
    view_dispatcher_switch_to_view(seader->view_dispatcher, SeaderViewMenu);
    // a SAM put in while a scan or a settings screen was open went unreported there
    if(no_sam && seader->uart->ccid.has_sam) {
        view_dispatcher_send_custom_event(seader->view_dispatcher, SeaderWorkerEventSamPresent);
    }
}

bool seader_scene_read_uhf_menu_on_event(void* context, SceneManagerEvent event) {
    Seader* seader = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom) {
        SeaderUhfReadMode mode = SeaderUhfReadModeNone;
        if(event.event == SubmenuIndexSio) {
            if(seader_scene_read_uhf_menu_sam_has_keys(seader)) {
                mode = SeaderUhfReadModeSio;
            }
            consumed = true;
        } else if(event.event == SubmenuIndexEpc) {
            mode = SeaderUhfReadModeEpc;
            consumed = true;
        } else if(event.event == SubmenuIndexTid) {
            mode = SeaderUhfReadModeTid;
            consumed = true;
        } else if(event.event == SubmenuIndexRelock) {
            if(seader_scene_read_uhf_menu_sam_has_keys(seader)) mode = SeaderUhfReadModeRelock;
            consumed = true;
        } else if(event.event == SubmenuIndexNoModule) {
            consumed = true;
        } else if(
            !seader->sam_present &&
            (event.event == SubmenuIndexScan || event.event == SubmenuIndexSettings ||
             event.event == SubmenuIndexSaved)) {
            scene_manager_set_scene_state(
                seader->scene_manager, SeaderSceneReadUhfMenu, event.event);
            scene_manager_next_scene(
                seader->scene_manager,
                event.event == SubmenuIndexScan     ? SeaderSceneUhfScan :
                event.event == SubmenuIndexSettings ? SeaderSceneUhfSettings :
                                                      SeaderSceneFileSelect);
            consumed = true;
        } else if(
            !seader->sam_present && (event.event == SeaderWorkerEventSamPresent ||
                                     event.event == SeaderWorkerEventSamWrong)) {
            // a card went in while this menu stood in for the SAM menu
            consumed = scene_manager_previous_scene(seader->scene_manager);
            view_dispatcher_send_custom_event(seader->view_dispatcher, event.event);
        }

        if(mode != SeaderUhfReadModeNone) {
            scene_manager_set_scene_state(
                seader->scene_manager, SeaderSceneReadUhfMenu, event.event);
            seader->uhf_read_mode = mode;
            scene_manager_next_scene(seader->scene_manager, SeaderSceneReadUhf);
        }
    } else if(event.type == SceneManagerEventTypeBack) {
        seader_uhf_session_end(seader);
        consumed = scene_manager_previous_scene(seader->scene_manager);
    }

    return consumed;
}

void seader_scene_read_uhf_menu_on_exit(void* context) {
    Seader* seader = context;
    if(seader->submenu) {
        submenu_reset(seader->submenu);
    }
}
