#include "../nfc_magic_app_i.h"

enum ItemIndex {
    ItemIndexCheck,
    ItemIndexGen4Actions,
};

void nfc_magic_scene_start_on_enter(void* context) {
    NfcMagicApp* instance = context;

    gen4_password_reset(&instance->gen4_password);

    MagicModel* model = nfc_magic_app_open_screen(instance, MagicScreenList, "NFC Magic", NULL);
    magic_model_add_item(model, ItemIndexCheck, "Check card", NULL);
    magic_model_add_item(model, ItemIndexGen4Actions, "Gen 4 actions", NULL);
    magic_model_select_item(
        model, scene_manager_get_scene_state(instance->scene_manager, NfcMagicSceneStart));
    nfc_magic_app_show_screen(instance);
}

bool nfc_magic_scene_start_on_event(void* context, SceneManagerEvent event) {
    NfcMagicApp* instance = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom) {
        if(event.event == ItemIndexCheck || event.event == ItemIndexGen4Actions) {
            scene_manager_set_scene_state(
                instance->scene_manager, NfcMagicSceneStart, event.event);
            scene_manager_next_scene(
                instance->scene_manager,
                (event.event == ItemIndexCheck) ? NfcMagicSceneCheck :
                                                  NfcMagicSceneGen4ActionsMenu);
            consumed = true;
        }
    } else if(event.type == SceneManagerEventTypeTick) {
        // Not on enter: it can be a scene of the plugin that switched to this one
        nfc_magic_plugin_loader_unload(instance->plugin_loader);
        // Up to 4 KB each: the last dump, and the last card's keys
        nfc_device_clear(instance->source_dev);
        nfc_device_clear(instance->target_dev);
        consumed = true;
    }

    return consumed;
}

void nfc_magic_scene_start_on_exit(void* context) {
    UNUSED(context);
}
