#include "../nfc_magic_app_i.h"

static void nfc_magic_scene_write_uid_confirm_widget_callback(
    GuiButtonType result,
    InputType type,
    void* context) {
    NfcMagicApp* instance = context;

    if(type == InputTypeShort) {
        view_dispatcher_send_custom_event(instance->view_dispatcher, result);
    }
}

static void nfc_magic_scene_write_uid_confirm_cat_uid(
    FuriString* text,
    const char* label,
    const uint8_t* uid,
    uint8_t uid_len) {
    furi_string_cat_str(text, label);
    for(uint8_t i = 0; i < uid_len; i++) {
        furi_string_cat_printf(text, " %02X", uid[i]);
    }
    furi_string_cat_str(text, "\n");
}

void nfc_magic_scene_write_uid_confirm_on_enter(void* context) {
    NfcMagicApp* instance = context;
    Widget* widget = instance->widget;
    FuriString* text = furi_string_alloc();

    // A tag that only answered its backdoor has no UID from the scan to show.
    if(instance->card_uid_len == instance->new_uid_len) {
        nfc_magic_scene_write_uid_confirm_cat_uid(
            text, "Now:", instance->card_uid, instance->new_uid_len);
    }
    nfc_magic_scene_write_uid_confirm_cat_uid(
        text, "New:", instance->new_uid, instance->new_uid_len);

    // The text scroll element breaks lines at whatever character overflows, mid-word too:
    // every line below is broken by hand to fit.
    if(nfc_magic_uid_has_cascade_tag_clash(instance->new_uid, instance->new_uid_len)) {
        furi_string_cat_printf(
            text,
            "Some readers see 88 in\nbyte %u as a cascade tag.\n",
            instance->new_uid_len == 4 ? 1 : 4);
    }
    if(instance->protocol == NfcMagicProtocolGen4) {
        // The poller checks the live config; what the scan saw may be out of date by now.
        furi_string_cat_str(text, "Turns shadow mode off.\n");
    }
    if(instance->protocol == NfcMagicProtocolGen2 ||
       instance->protocol == NfcMagicProtocolClassic) {
        // FUID tags answer like Gen 2 until their block 0 is written once.
        furi_string_cat_str(text, "FUID tags lock after this.\n");
    }
    furi_string_trim(text);

    widget_add_string_element(widget, 0, 0, AlignLeft, AlignTop, FontPrimary, "Write this UID?");
    // Height 34 shows three lines, all above the buttons. Lines sit 11 px apart, so 29-34 keep
    // the fourth line hidden, and only those heights stop the scroll exactly at the last line.
    widget_add_text_scroll_element(widget, 0, 13, 128, 34, furi_string_get_cstr(text));
    widget_add_button_element(
        widget,
        GuiButtonTypeLeft,
        "Back",
        nfc_magic_scene_write_uid_confirm_widget_callback,
        instance);
    widget_add_button_element(
        widget,
        GuiButtonTypeCenter,
        "Write",
        nfc_magic_scene_write_uid_confirm_widget_callback,
        instance);

    furi_string_free(text);

    view_dispatcher_switch_to_view(instance->view_dispatcher, NfcMagicAppViewWidget);
}

bool nfc_magic_scene_write_uid_confirm_on_event(void* context, SceneManagerEvent event) {
    NfcMagicApp* instance = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom) {
        if(event.event == GuiButtonTypeLeft) {
            consumed = scene_manager_previous_scene(instance->scene_manager);
        } else if(event.event == GuiButtonTypeCenter) {
            if(instance->protocol == NfcMagicProtocolGen2 ||
               instance->protocol == NfcMagicProtocolClassic) {
                // Block 0 is behind sector 0's keys: the dict attack finds them and reads it.
                scene_manager_next_scene(
                    instance->scene_manager, NfcMagicSceneMfClassicDictAttack);
            } else {
                scene_manager_next_scene(instance->scene_manager, NfcMagicSceneWrite);
            }
            consumed = true;
        }
    }
    return consumed;
}

void nfc_magic_scene_write_uid_confirm_on_exit(void* context) {
    NfcMagicApp* instance = context;

    widget_reset(instance->widget);
}
