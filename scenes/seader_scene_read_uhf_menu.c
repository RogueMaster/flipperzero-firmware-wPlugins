#include "../seader_i.h"
#include "../trace_log.h"

#define TAG "SeaderSceneReadUhfMenu"

enum SubmenuIndex {
    SubmenuIndexSio,
    SubmenuIndexEpc,
    SubmenuIndexTid,
    SubmenuIndexRelock,
    SubmenuIndexNoModule,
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
    if(!submenu) {
        return;
    }

    seader->uhf_read_mode = SeaderUhfReadModeNone;
    const bool module_present = seader_uhf_session_begin(seader);
#ifndef SEADER_USB_TEST_MODE
    if(!module_present &&
       seader_plugin_settings_is_enabled(&seader->plugin_settings, SeaderPluginUhf)) {
        seader_plugin_settings_set(&seader->plugin_settings, SeaderPluginUhf, false);
        seader_plugin_settings_save(&seader->plugin_settings);
        notification_message(seader->notifications, &sequence_error);
    }
#endif

    submenu_reset(submenu);
    if(module_present) {
        submenu_add_item(
            submenu,
            seader_scene_read_uhf_menu_sam_has_keys(seader) ? "Read SIO" : "SAM lacks UHF config",
            SubmenuIndexSio,
            seader_scene_read_uhf_menu_submenu_callback,
            seader);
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
        if(seader_scene_read_uhf_menu_sam_has_keys(seader)) {
            submenu_add_item(
                submenu,
                "Retry relock",
                SubmenuIndexRelock,
                seader_scene_read_uhf_menu_submenu_callback,
                seader);
        }
        submenu_set_selected_item(
            submenu, scene_manager_get_scene_state(seader->scene_manager, SeaderSceneReadUhfMenu));
    } else {
        submenu_add_item(
            submenu,
            "UHF unavailable",
            SubmenuIndexNoModule,
            seader_scene_read_uhf_menu_submenu_callback,
            seader);
    }
    view_dispatcher_switch_to_view(seader->view_dispatcher, SeaderViewMenu);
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
