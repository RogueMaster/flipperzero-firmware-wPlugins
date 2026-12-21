#include "../seader_i.h"
#include "../resource_instrumentation.h"
enum SubmenuIndex {
    SubmenuIndexRead,
    SubmenuIndexSaved,
    SubmenuIndexReaderEmulation,
    SubmenuIndexReaderName,
    SubmenuIndexAPDURunner,
    SubmenuIndexReadConfigCard,
    SubmenuIndexSamInfo,
    SubmenuIndexReadUhf,
    SubmenuIndexUhfSettings,
    SubmenuIndexPluginSettings,
    SubmenuIndexScanUhf,
};

static uint8_t fwChecks = 3;

void seader_scene_sam_present_submenu_callback(void* context, uint32_t index);

static void seader_scene_sam_present_rebuild_menu(Seader* seader, uint32_t selected_item) {
    Submenu* submenu = seader_get_submenu(seader);
    submenu_reset(submenu);

    submenu_add_item(
        submenu, "Read HF", SubmenuIndexRead, seader_scene_sam_present_submenu_callback, seader);
    if(seader_board_class_supports_uhf(seader->board_class) &&
       seader_plugin_settings_is_enabled(&seader->plugin_settings, SeaderPluginUhf)) {
        submenu_add_item(
            submenu,
            "Read UHF",
            SubmenuIndexReadUhf,
            seader_scene_sam_present_submenu_callback,
            seader);
        submenu_add_item(
            submenu,
            "UHF Settings",
            SubmenuIndexUhfSettings,
            seader_scene_sam_present_submenu_callback,
            seader);
        submenu_add_item(
            submenu,
            "Scan UHF",
            SubmenuIndexScanUhf,
            seader_scene_sam_present_submenu_callback,
            seader);
    }
    submenu_add_item(
        submenu,
        seader_label_saved,
        SubmenuIndexSaved,
        seader_scene_sam_present_submenu_callback,
        seader);

    if(seader_plugin_settings_is_enabled(&seader->plugin_settings, SeaderPluginUsbCcid)) {
        submenu_add_item(
            submenu,
            "USB SAM Reader",
            SubmenuIndexReaderEmulation,
            seader_scene_sam_present_submenu_callback,
            seader);
        submenu_add_item(
            submenu,
            "USB Reader Name",
            SubmenuIndexReaderName,
            seader_scene_sam_present_submenu_callback,
            seader);
    }

    submenu_add_item(
        submenu,
        "Plugins",
        SubmenuIndexPluginSettings,
        seader_scene_sam_present_submenu_callback,
        seader);

    if(seader->is_debug_enabled) {
        submenu_add_item(
            submenu,
            "Read Config Card",
            SubmenuIndexReadConfigCard,
            seader_scene_sam_present_submenu_callback,
            seader);
    }

    if(apdu_log_check_presence(SEADER_APDU_RUNNER_FILE_NAME)) {
        submenu_add_item(
            submenu,
            "Run APDUs",
            SubmenuIndexAPDURunner,
            seader_scene_sam_present_submenu_callback,
            seader);
    }
    submenu_add_item(
        submenu,
        seader->sam_key_label,
        SubmenuIndexSamInfo,
        seader_scene_sam_present_submenu_callback,
        seader);

    if(seader->sam_version[0] != 0 && seader->sam_version[1] != 0) {
        fwChecks = 0;
    }

    submenu_set_selected_item(submenu, selected_item);
    view_dispatcher_switch_to_view(seader->view_dispatcher, SeaderViewMenu);
}

void seader_scene_sam_present_submenu_callback(void* context, uint32_t index) {
    Seader* seader = context;
    view_dispatcher_send_custom_event(seader->view_dispatcher, index);
}

void seader_scene_sam_present_on_update(void* context) {
    Seader* seader = context;
    seader_scene_sam_present_rebuild_menu(
        seader, scene_manager_get_scene_state(seader->scene_manager, SeaderSceneSamPresent));
}

void seader_scene_sam_present_on_enter(void* context) {
    Seader* seader = context;
    // a UHF read can end here without passing back through its menu
    seader_uhf_session_end(seader);
    seader_resource_instrumentation_transition(SeaderResourceCheckpointSamReady);
#ifndef SEADER_USB_TEST_MODE
    if(seader_plugin_settings_is_enabled(&seader->plugin_settings, SeaderPluginUhf) &&
       !seader_board_class_supports_uhf(seader->board_class)) {
        seader_plugin_settings_set(&seader->plugin_settings, SeaderPluginUhf, false);
        seader_plugin_settings_save(&seader->plugin_settings);
        notification_message(seader->notifications, &sequence_error);
    }
#endif
    seader_scene_sam_present_on_update(seader);
}

bool seader_scene_sam_present_on_event(void* context, SceneManagerEvent event) {
    Seader* seader = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom) {
        if(seader->sam_present_menu_guard_active &&
           (event.event == SubmenuIndexRead || event.event == SubmenuIndexSaved ||
            event.event == SubmenuIndexReaderEmulation || event.event == SubmenuIndexReaderName ||
            event.event == SubmenuIndexAPDURunner || event.event == SubmenuIndexReadConfigCard ||
            event.event == SubmenuIndexSamInfo || event.event == SubmenuIndexReadUhf ||
            event.event == SubmenuIndexUhfSettings || event.event == SubmenuIndexScanUhf ||
            event.event == SubmenuIndexPluginSettings)) {
            seader->sam_present_menu_guard_active = false;
            consumed = true;
        } else if(event.event == SubmenuIndexRead) {
            scene_manager_set_scene_state(
                seader->scene_manager, SeaderSceneSamPresent, event.event);
            scene_manager_next_scene(seader->scene_manager, SeaderSceneRead);
            consumed = true;
        } else if(event.event == SubmenuIndexReadUhf) {
            scene_manager_set_scene_state(
                seader->scene_manager, SeaderSceneSamPresent, event.event);
            scene_manager_next_scene(seader->scene_manager, SeaderSceneReadUhfMenu);
            consumed = true;
        } else if(event.event == SubmenuIndexUhfSettings) {
            scene_manager_set_scene_state(
                seader->scene_manager, SeaderSceneSamPresent, event.event);
            scene_manager_next_scene(seader->scene_manager, SeaderSceneUhfSettings);
            consumed = true;
        } else if(event.event == SubmenuIndexScanUhf) {
            scene_manager_set_scene_state(
                seader->scene_manager, SeaderSceneSamPresent, event.event);
            scene_manager_next_scene(seader->scene_manager, SeaderSceneUhfScan);
            consumed = true;
        } else if(event.event == SubmenuIndexReadConfigCard) {
            scene_manager_set_scene_state(
                seader->scene_manager, SeaderSceneSamPresent, SubmenuIndexReadConfigCard);
            scene_manager_next_scene(seader->scene_manager, SeaderSceneReadConfigCard);
            consumed = true;
        } else if(event.event == SubmenuIndexSamInfo) {
            scene_manager_set_scene_state(
                seader->scene_manager, SeaderSceneSamPresent, event.event);
            scene_manager_next_scene(seader->scene_manager, SeaderSceneSamInfo);
            consumed = true;
        } else if(event.event == SubmenuIndexSaved) {
            scene_manager_set_scene_state(
                seader->scene_manager, SeaderSceneSamPresent, event.event);
            scene_manager_next_scene(seader->scene_manager, SeaderSceneFileSelect);
            consumed = true;
        } else if(event.event == SubmenuIndexReaderEmulation) {
            scene_manager_set_scene_state(
                seader->scene_manager, SeaderSceneSamPresent, event.event);
            scene_manager_next_scene(seader->scene_manager, SeaderSceneReader);
            consumed = true;
        } else if(event.event == SubmenuIndexReaderName) {
            scene_manager_set_scene_state(
                seader->scene_manager, SeaderSceneSamPresent, event.event);
            scene_manager_next_scene(seader->scene_manager, SeaderSceneReaderManuf);
            consumed = true;
        } else if(event.event == SubmenuIndexPluginSettings) {
            scene_manager_set_scene_state(
                seader->scene_manager, SeaderSceneSamPresent, event.event);
            scene_manager_next_scene(seader->scene_manager, SeaderScenePluginSettings);
            consumed = true;
        } else if(event.event == SeaderWorkerEventSamMissing) {
            seader->board_status = seader_board_status_on_sam_missing(seader->board_status);
            scene_manager_next_scene(seader->scene_manager, SeaderSceneSamMissing);
            consumed = true;
        } else if(event.event == SubmenuIndexAPDURunner) {
            scene_manager_set_scene_state(
                seader->scene_manager, SeaderSceneSamPresent, event.event);
            scene_manager_next_scene(seader->scene_manager, SeaderSceneAPDURunner);
            consumed = true;
        } else if(event.event == SeaderWorkerEventHfTeardownComplete) {
            consumed = seader_hf_finish_teardown_action(seader);
        } else if(event.event == SeaderCustomEventSamStatusUpdated) {
            Submenu* submenu = seader_get_submenu(seader);
            if(submenu) {
                seader_scene_sam_present_rebuild_menu(seader, submenu_get_selected_item(submenu));
            }
            consumed = true;
        }
    } else if(event.type == SceneManagerEventTypeBack) {
        consumed = seader_hf_request_teardown(seader, SeaderHfTeardownActionStopApp);
    } else if(event.type == SceneManagerEventTypeTick) {
        if(seader->sam_present_menu_guard_active) {
            seader->sam_present_menu_guard_active = false;
        }
        if(seader_sam_is_starting_up(seader)) {
            // SAM powered on again in the background: wait as at app start
            seader->start_sam_present = true;
            scene_manager_next_scene(seader->scene_manager, SeaderSceneStart);
        } else if(fwChecks > 0 && seader->sam_version[0] != 0 && seader->sam_version[1] != 0) {
            fwChecks--;
            Submenu* submenu = seader_get_submenu(seader);
            if(submenu) {
                seader_scene_sam_present_rebuild_menu(seader, submenu_get_selected_item(submenu));
            }
        }
    }

    return consumed;
}

void seader_scene_sam_present_on_exit(void* context) {
    Seader* seader = context;
    if(seader->submenu) {
        submenu_reset(seader->submenu);
    }
}
