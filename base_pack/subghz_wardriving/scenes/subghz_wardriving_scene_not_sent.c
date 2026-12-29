#include "../subghz_wardriving_i.h"

// The scene state is the SubGhzTxRxStartTxState
void subghz_scene_not_sent_on_enter(void* context) {
    SubGhz* subghz = context;
    const SubGhzTxRxStartTxState state =
        scene_manager_get_scene_state(subghz->scene_manager, SubGhzSceneNotSent);
    const char* text = NULL;
    switch(state) {
    case SubGhzTxRxStartTxStateErrorOnlyRx:
        text = "Receive only on\nthis frequency";
        break;
    case SubGhzTxRxStartTxStateErrorNoEncoder:
        text = "The Flipper can't\nsend this type";
        break;
    case SubGhzTxRxStartTxStateErrorNoAnswer:
        text = "Check the radio\nmodule";
        break;
    case SubGhzTxRxStartTxStateErrorNoMemory:
        text = (subghz_wardriving_history_get_count(subghz->history) > 1) ?
                   "Delete others\nto send this" :
                   "Restart the app\nand try again";
        break;
    default:
        text = "Its data can't be\nread";
    }
    // Still that of the signal, RX is off
    const SubGhzRadioPreset preset = subghz_wardriving_txrx_get_preset(subghz->txrx);

    SubGhzPanelModel* model = subghz_panel_open(subghz->panel, subghz_screen_not_sent);
    strlcpy(model->title, subghz_tx_error_text(state), sizeof(model->title));
    strlcpy(model->text, text, sizeof(model->text));
    subghz_panel_set_radio(model, &preset);
    subghz_panel_unlock(subghz->panel);
    view_dispatcher_switch_to_view(subghz->view_dispatcher, SubGhzViewIdPanel);
}

bool subghz_scene_not_sent_on_event(void* context, SceneManagerEvent event) {
    SubGhz* subghz = context;
    if((event.type == SceneManagerEventTypeCustom) &&
       (event.event == SUBGHZ_PANEL_KEY(InputKeyLeft, InputTypeShort))) {
        scene_manager_previous_scene(subghz->scene_manager);
        return true;
    }
    return false;
}

void subghz_scene_not_sent_on_exit(void* context) {
    UNUSED(context);
}
