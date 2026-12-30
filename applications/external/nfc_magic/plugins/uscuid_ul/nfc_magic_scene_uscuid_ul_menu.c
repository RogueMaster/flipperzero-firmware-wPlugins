#include "../../nfc_magic_app_i.h"

#include <nfc/helpers/nfc_data_generator.h>

enum ItemIndex {
    ItemIndexWrite,
    ItemIndexWriteUid,
    ItemIndexWipe,
    ItemIndexUnlock,
};

// Map a recognised USCUID-UL type to its "Add manually" default-dump generator.
static NfcDataGeneratorType nfc_magic_uscuid_ul_wipe_generator(MfUltralightType type) {
    switch(type) {
    case MfUltralightTypeUL11:
        return NfcDataGeneratorTypeMfUltralightEV1_11;
    case MfUltralightTypeNTAG213:
        return NfcDataGeneratorTypeNTAG213;
    case MfUltralightTypeNTAG215:
        return NfcDataGeneratorTypeNTAG215;
    case MfUltralightTypeNTAG216:
        return NfcDataGeneratorTypeNTAG216;
    case MfUltralightTypeUL21:
    default: // UL21, and UL-5 (Origin) which is physically a UL21
        return NfcDataGeneratorTypeMfUltralightEV1_21;
    }
}

// Wipe = a factory-default dump for the detected type (config/PWD/lock reset) with a zeroed UID
// (valid BCC0 = 0x88). Synthesized into the source device; the existing write engine then clones
// it onto the tag, using the armed password if one is set.
static void nfc_magic_uscuid_ul_menu_fill_wipe_dump(NfcMagicApp* instance) {
    nfc_data_generator_fill_data(
        nfc_magic_uscuid_ul_wipe_generator(instance->uscuid_ul_data.type), instance->source_dev);

    MfUltralightData* data = mf_ultralight_alloc();
    mf_ultralight_copy(data, nfc_device_get_data(instance->source_dev, NfcProtocolMfUltralight));
    memset(data->page[0].data, 0, MF_ULTRALIGHT_PAGE_SIZE);
    data->page[0].data[3] = 0x88; // BCC0 = CT ^ 0 ^ 0 ^ 0
    memset(data->page[1].data, 0, MF_ULTRALIGHT_PAGE_SIZE);
    memset(data->page[2].data, 0, MF_ULTRALIGHT_PAGE_SIZE);
    nfc_device_set_data(instance->source_dev, NfcProtocolMfUltralight, data);
    mf_ultralight_free(data);
}

void nfc_magic_scene_uscuid_ul_menu_on_enter(void* context) {
    NfcMagicApp* instance = context;

    MagicModel* model = nfc_magic_app_open_card_menu(instance);
    magic_model_add_item(model, ItemIndexWrite, "Write", NULL);
    if(nfc_magic_app_get_write_uid_len(instance) != 0) {
        magic_model_add_item(model, ItemIndexWriteUid, "Write UID", NULL);
    }
    // Wipe is offered for any writable USCUID-UL: the recognised types and UL-5 (a UL21).
    // Same gate as the write path; excludes UL-C, UL-Y/unknown and not-detected.
    if(uscuid_ul_data_is_writable(&instance->uscuid_ul_data)) {
        magic_model_add_item(model, ItemIndexWipe, "Wipe", NULL);
    }
    // PWD-AUTH only works on the direct/ATS transport (wakeup None); not the backdoor path.
    if(instance->uscuid_ul_data.wakeup == UscuidUlWakeupNone) {
        magic_model_add_item(
            model,
            ItemIndexUnlock,
            "Unlock with password",
            instance->uscuid_ul_password_set ? "Set" : NULL);
    }
    magic_model_select_item(
        model, scene_manager_get_scene_state(instance->scene_manager, NfcMagicSceneUscuidUlMenu));
    nfc_magic_app_show_screen(instance);
}

bool nfc_magic_scene_uscuid_ul_menu_on_event(void* context, SceneManagerEvent event) {
    NfcMagicApp* instance = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom) {
        if(event.event <= ItemIndexUnlock) {
            scene_manager_set_scene_state(
                instance->scene_manager, NfcMagicSceneUscuidUlMenu, event.event);
            consumed = true;
        }
        if(event.event == ItemIndexWrite) {
            scene_manager_next_scene(instance->scene_manager, NfcMagicSceneFileSelect);
        } else if(event.event == ItemIndexWriteUid) {
            nfc_magic_app_enter_write_uid(instance);
        } else if(event.event == ItemIndexWipe) {
            nfc_magic_uscuid_ul_menu_fill_wipe_dump(instance);
            scene_manager_next_scene(instance->scene_manager, NfcMagicSceneWipeConfirm);
        } else if(event.event == ItemIndexUnlock) {
            scene_manager_next_scene(instance->scene_manager, NfcMagicSceneUscuidUlPwdInput);
        }
    } else if(event.type == SceneManagerEventTypeBack) {
        nfc_magic_app_switch_to_start(instance);
        consumed = true;
    }

    return consumed;
}

void nfc_magic_scene_uscuid_ul_menu_on_exit(void* context) {
    UNUSED(context);
}
