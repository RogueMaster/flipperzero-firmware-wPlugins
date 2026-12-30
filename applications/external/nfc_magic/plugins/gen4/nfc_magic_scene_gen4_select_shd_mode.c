#include "../../nfc_magic_app_i.h"

// An item's id is its mode
static const Gen4ShadowMode nfc_magic_shadow_modes[] = {
    Gen4ShadowModeDisabled,
    Gen4ShadowModePreWrite,
    Gen4ShadowModeRestore,
    Gen4ShadowModeHighSpeedDisabled,
    Gen4ShadowModeSplit,
};

void nfc_magic_scene_gen4_select_shd_mode_on_enter(void* context) {
    NfcMagicApp* instance = context;

    const Gen4ShadowMode current = instance->gen4_data->config.data_parsed.gtu_mode;
    MagicModel* model =
        nfc_magic_app_open_screen(instance, MagicScreenList, "Shadow mode", "Gen 4");
    for(size_t i = 0; i < COUNT_OF(nfc_magic_shadow_modes); i++) {
        const Gen4ShadowMode mode = nfc_magic_shadow_modes[i];
        const bool is_current = (mode == current);
        magic_model_add_item(
            model, mode, nfc_magic_text_shadow_mode(mode), is_current ? "now" : NULL);
        if(is_current) model->list.items[i].glyph = InkGlyphCheck;
    }
    magic_model_select_item(model, current);
    nfc_magic_app_show_screen(instance);
}

bool nfc_magic_scene_gen4_select_shd_mode_on_event(void* context, SceneManagerEvent event) {
    NfcMagicApp* instance = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom) {
        for(size_t i = 0; i < COUNT_OF(nfc_magic_shadow_modes); i++) {
            if(event.event != nfc_magic_shadow_modes[i]) continue;
            instance->gen4_shadow_mode = nfc_magic_shadow_modes[i];
            instance->gen4_action = NfcMagicGen4ActionSetShadowMode;
            scene_manager_next_scene(instance->scene_manager, NfcMagicSceneGen4Run);
            consumed = true;
            break;
        }
    }

    return consumed;
}

void nfc_magic_scene_gen4_select_shd_mode_on_exit(void* context) {
    UNUSED(context);
}
