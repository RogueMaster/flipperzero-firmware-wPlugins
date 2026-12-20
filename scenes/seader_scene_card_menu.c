#include "../seader_i.h"

enum SubmenuIndex {
    SubmenuIndexSave,
    SubmenuIndexSavePicopass,
    SubmenuIndexSaveRFID,
    SubmenuIndexSaveSR,
    SubmenuIndexSaveMFC,
};

void seader_scene_card_menu_submenu_callback(void* context, uint32_t index) {
    Seader* seader = context;

    view_dispatcher_send_custom_event(seader->view_dispatcher, index);
}

void seader_scene_card_menu_on_enter(void* context) {
    Seader* seader = context;
    SeaderCredential* credential = seader->credential;
    Submenu* submenu = seader_get_submenu(seader);
    if(!submenu) {
        return;
    }

    submenu_add_item(
        submenu, "Save", SubmenuIndexSave, seader_scene_card_menu_submenu_callback, seader);
    submenu_add_item(
        submenu,
        "Save Picopass",
        SubmenuIndexSavePicopass,
        seader_scene_card_menu_submenu_callback,
        seader);
    submenu_add_item(
        submenu,
        "Save RFID",
        SubmenuIndexSaveRFID,
        seader_scene_card_menu_submenu_callback,
        seader);
    if(credential->sio[0] == 0x30 && credential->diversifier_len == PICOPASS_UID_LEN) {
        submenu_add_item(
            submenu,
            "Save SR",
            SubmenuIndexSaveSR,
            seader_scene_card_menu_submenu_callback,
            seader);
    }
    submenu_add_item(
        submenu, "Save MFC", SubmenuIndexSaveMFC, seader_scene_card_menu_submenu_callback, seader);

    submenu_set_selected_item(
        submenu, scene_manager_get_scene_state(seader->scene_manager, SeaderSceneCardMenu));

    view_dispatcher_switch_to_view(seader->view_dispatcher, SeaderViewMenu);
}

bool seader_scene_card_menu_on_event(void* context, SceneManagerEvent event) {
    Seader* seader = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom) {
        SeaderCredentialSaveFormat save_format;
        if(event.event == SubmenuIndexSave) {
            save_format = SeaderCredentialSaveFormatAgnostic;
        } else if(event.event == SubmenuIndexSavePicopass) {
            save_format = SeaderCredentialSaveFormatPicopass;
        } else if(event.event == SubmenuIndexSaveRFID) {
            save_format = SeaderCredentialSaveFormatRFID;
        } else if(event.event == SubmenuIndexSaveSR) {
            save_format = SeaderCredentialSaveFormatSR;
        } else if(event.event == SubmenuIndexSaveMFC) {
            save_format = SeaderCredentialSaveFormatMFC;
        } else {
            return false;
        }
        scene_manager_set_scene_state(seader->scene_manager, SeaderSceneCardMenu, event.event);
        seader->credential->save_format = save_format;
        const SeaderUhfReadMode uhf_read_mode = seader->uhf_read_mode;
        seader_uhf_session_end(seader);
        seader->uhf_read_mode = uhf_read_mode;
        consumed = seader_hf_request_teardown(seader, SeaderHfTeardownActionPrepareSave);
    } else if(event.type == SceneManagerEventTypeBack) {
        consumed = scene_manager_previous_scene(seader->scene_manager);
    }

    return consumed;
}

void seader_scene_card_menu_on_exit(void* context) {
    Seader* seader = context;

    if(seader->submenu) {
        submenu_reset(seader->submenu);
    }
}
