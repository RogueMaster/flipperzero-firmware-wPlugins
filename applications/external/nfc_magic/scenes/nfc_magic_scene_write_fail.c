#include "../nfc_magic_app_i.h"

void nfc_magic_scene_write_fail_widget_callback(
    GuiButtonType result,
    InputType type,
    void* context) {
    NfcMagicApp* instance = context;
    if(type == InputTypeShort) {
        view_dispatcher_send_custom_event(instance->view_dispatcher, result);
    }
}

void nfc_magic_scene_write_fail_on_enter(void* context) {
    NfcMagicApp* instance = context;
    Widget* widget = instance->widget;

    notification_message(instance->notifications, &sequence_error);

    widget_add_icon_element(widget, 83, 22, &I_WarningDolphinFlip_45x42);
    widget_add_string_element(
        widget, 64, 0, AlignCenter, AlignTop, FontPrimary, "Failed to Write");

    const NfcMagicWriteFailReason reason =
        scene_manager_get_scene_state(instance->scene_manager, NfcMagicSceneWriteFail);
    // A UID write that stopped partway can leave the UID and a BCC out of step; writing it again
    // to the same tag puts both right, so that is what the generic text says in UID mode.
    const char* text = instance->write_uid_mode ? "UID write\ndidn't finish.\nRetry same tag" :
                                                  "Something went\nwrong while\nwriting";
    if(reason == NfcMagicWriteFailReasonUidNotRead) {
        text = "Couldn't read\nsector 0 with\nthe keys found";
    } else if(reason == NfcMagicWriteFailReasonUidLocked) {
        text = "No found key\nmay write\nblock 0";
    } else if(reason == NfcMagicWriteFailReasonUidWrongCard) {
        text = "Not the card\nthat was\nscanned";
    } else if(reason == NfcMagicWriteFailReasonCardLost) {
        text = "Card removed.\nNothing was\nwritten";
    }
    widget_add_string_multiline_element(widget, 0, 13, AlignLeft, AlignTop, FontSecondary, text);

    widget_add_button_element(
        widget, GuiButtonTypeLeft, "Retry", nfc_magic_scene_write_fail_widget_callback, instance);
    widget_add_button_element(
        widget, GuiButtonTypeRight, "Exit", nfc_magic_scene_write_fail_widget_callback, instance);

    // Setup and start worker
    view_dispatcher_switch_to_view(instance->view_dispatcher, NfcMagicAppViewWidget);
}

bool nfc_magic_scene_write_fail_on_event(void* context, SceneManagerEvent event) {
    NfcMagicApp* instance = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom) {
        if(event.event == GuiButtonTypeLeft) {
            consumed = nfc_magic_app_retry(instance);
        } else if(event.event == GuiButtonTypeRight) {
            consumed = scene_manager_search_and_switch_to_previous_scene(
                instance->scene_manager, NfcMagicSceneStart);
        }
    } else if(event.type == SceneManagerEventTypeBack) {
        nfc_magic_app_switch_to_card_menu(instance);
        consumed = true;
    }
    return consumed;
}

void nfc_magic_scene_write_fail_on_exit(void* context) {
    NfcMagicApp* instance = context;

    // Only the screen that found the reason sets one; every other way in shows the generic text.
    scene_manager_set_scene_state(
        instance->scene_manager, NfcMagicSceneWriteFail, NfcMagicWriteFailReasonGeneric);
    widget_reset(instance->widget);
}
