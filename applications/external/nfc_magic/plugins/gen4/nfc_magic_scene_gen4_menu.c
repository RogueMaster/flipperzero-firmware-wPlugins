#include "../../nfc_magic_app_i.h"

enum ItemIndex {
    ItemIndexWrite,
    ItemIndexWriteUid,
    ItemIndexWipe,
    ItemIndexShadowMode,
    ItemIndexDirectWrite,
    ItemIndexPassword,
    ItemIndexInfo,
};

void nfc_magic_scene_gen4_menu_on_enter(void* context) {
    NfcMagicApp* instance = context;

    const Gen4Config* config = &instance->gen4_data->config;
    MagicModel* model = nfc_magic_app_open_card_menu(instance);
    magic_model_add_item(model, ItemIndexWrite, "Write", NULL);
    if(nfc_magic_app_get_write_uid_len(instance) != 0) {
        magic_model_add_item(model, ItemIndexWriteUid, "Write UID", NULL);
    }
    magic_model_add_item(model, ItemIndexWipe, "Wipe", NULL);
    magic_model_add_item(
        model,
        ItemIndexShadowMode,
        "Shadow mode",
        nfc_magic_text_shadow_mode(config->data_parsed.gtu_mode));
    magic_model_add_item(
        model,
        ItemIndexDirectWrite,
        "Direct write",
        nfc_magic_text_direct_write(config->data_parsed.direct_write_mode));
    magic_model_add_item(
        model,
        ItemIndexPassword,
        "Password",
        gen4_password_is_set(&instance->gen4_password) ? "Set" : "Default");
    magic_model_add_item(model, ItemIndexInfo, "Info", NULL);
    magic_model_select_item(
        model, scene_manager_get_scene_state(instance->scene_manager, NfcMagicSceneGen4Menu));
    nfc_magic_app_show_screen(instance);
}

bool nfc_magic_scene_gen4_menu_on_event(void* context, SceneManagerEvent event) {
    NfcMagicApp* instance = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom) {
        if(event.event <= ItemIndexInfo) {
            scene_manager_set_scene_state(
                instance->scene_manager, NfcMagicSceneGen4Menu, event.event);
            consumed = true;
        }
        if(event.event == ItemIndexWrite) {
            scene_manager_next_scene(instance->scene_manager, NfcMagicSceneFileSelect);
        } else if(event.event == ItemIndexWriteUid) {
            nfc_magic_app_enter_write_uid(instance);
        } else if(event.event == ItemIndexWipe) {
            scene_manager_next_scene(instance->scene_manager, NfcMagicSceneWipeConfirm);
        } else if(event.event == ItemIndexShadowMode) {
            scene_manager_next_scene(instance->scene_manager, NfcMagicSceneGen4SelectShdMode);
        } else if(event.event == ItemIndexDirectWrite) {
            const Gen4DirectWriteBlock0Mode mode =
                instance->gen4_data->config.data_parsed.direct_write_mode;
            instance->gen4_direct_write = (mode == Gen4DirectWriteBlock0ModeEnabled) ?
                                              Gen4DirectWriteBlock0ModeDisabled :
                                              Gen4DirectWriteBlock0ModeEnabled;
            instance->gen4_action = NfcMagicGen4ActionSetDirectWrite;
            scene_manager_next_scene(instance->scene_manager, NfcMagicSceneGen4Run);
        } else if(event.event == ItemIndexPassword) {
            scene_manager_next_scene(instance->scene_manager, NfcMagicSceneKeyInput);
        } else if(event.event == ItemIndexInfo) {
            instance->gen4_action = NfcMagicGen4ActionGetInfo;
            scene_manager_next_scene(instance->scene_manager, NfcMagicSceneGen4Run);
        }
    } else if(event.type == SceneManagerEventTypeBack) {
        // A card unlocked by hand came from the Gen 4 actions
        if(!gen4_password_is_set(&instance->gen4_password) ||
           !scene_manager_search_and_switch_to_previous_scene(
               instance->scene_manager, NfcMagicSceneGen4ActionsMenu)) {
            nfc_magic_app_switch_to_start(instance);
        }
        consumed = true;
    }

    return consumed;
}

void nfc_magic_scene_gen4_menu_on_exit(void* context) {
    UNUSED(context);
}
