#include "../nfc_magic_app_i.h"

// "More" leads to the card's menu, or for a confirmed USCUID-UL with an unknown preset to its raw
// config. UL-C and a config that wasn't confirmed have neither.
static bool nfc_magic_scene_magic_info_get_next(
    const NfcMagicApp* instance,
    NfcMagicPluginId* plugin,
    NfcMagicScene* scene) {
    switch(instance->protocol) {
    case NfcMagicProtocolGen1:
        *plugin = NfcMagicPluginIdGen1;
        *scene = NfcMagicSceneGen1Menu;
        return true;
    case NfcMagicProtocolGen2:
    case NfcMagicProtocolClassic:
        *plugin = NfcMagicPluginIdGen2;
        *scene = NfcMagicSceneGen2Menu;
        return true;
    case NfcMagicProtocolGen4:
        *plugin = NfcMagicPluginIdGen4;
        *scene = NfcMagicSceneGen4Menu;
        return true;
    case NfcMagicProtocolUscuidUlNotDetected:
        *plugin = NfcMagicPluginIdUscuidUl;
        *scene = NfcMagicSceneUscuidUlMenu;
        return true;
    case NfcMagicProtocolUscuidUl:
        *plugin = NfcMagicPluginIdUscuidUl;
        if(uscuid_ul_data_is_writable(&instance->uscuid_ul_data)) {
            *scene = NfcMagicSceneUscuidUlMenu;
            return true;
        }
        *scene = NfcMagicSceneUscuidUlCfg;
        return instance->uscuid_ul_data.is_uscuid_ul && !instance->uscuid_ul_data.type_known;
    case NfcMagicProtocolIso15693:
        *plugin = NfcMagicPluginIdIso15693;
        *scene = NfcMagicSceneIso15693;
        return true;
    default:
        return false;
    }
}

// Its UID is too long for beside the title, so the size goes there
static void
    nfc_magic_scene_magic_info_set_iso15693(const NfcMagicApp* instance, MagicModel* model) {
    static const struct {
        const char* name;
        const char* note;
    } text[] = {
        [Iso15693CardTypeUnknown] = {"NfcV card", "Only a write can tell"},
        [Iso15693CardTypeOrdinary] = {"NfcV card", "Likely an ordinary one"},
        [Iso15693CardTypeGen2] = {"NfcV Gen 2", ""},
        [Iso15693CardTypeGen3] = {"NfcV Gen 3", "Not supported yet"},
    };
    const Iso15693CardInfo* card = &instance->iso15693_card;
    if(card->block_count) {
        snprintf(model->info, sizeof(model->info), "%u blocks", card->block_count);
    } else {
        strlcpy(model->info, "ISO15693", sizeof(model->info));
    }
    strlcpy(model->message.head, text[card->type].name, MAGIC_TEXT_SIZE);
    nfc_magic_text_uid(
        model->message.line1, MAGIC_TEXT_SIZE, instance->card_uid, instance->card_uid_len);
    strlcpy(model->message.line2, text[card->type].note, MAGIC_TEXT_SIZE);
}

void nfc_magic_scene_magic_info_on_enter(void* context) {
    NfcMagicApp* instance = context;

    notification_message(instance->notifications, &sequence_success);

    // The others answer like an ordinary card would
    const bool confirmed = (instance->protocol == NfcMagicProtocolIso15693) ?
                               (instance->iso15693_card.type == Iso15693CardTypeGen2 ||
                                instance->iso15693_card.type == Iso15693CardTypeGen3) :
                               (instance->protocol != NfcMagicProtocolClassic &&
                                instance->protocol != NfcMagicProtocolUscuidUlNotDetected);

    char uid[NFC_MAGIC_TEXT_UID_SIZE];
    nfc_magic_text_uid_short(uid, sizeof(uid), instance->card_uid, instance->card_uid_len);

    MagicModel* model = nfc_magic_app_open_screen(
        instance, MagicScreenMessage, confirmed ? "Magic" : "Magic?", uid);
    magic_model_set_message(
        model,
        confirmed ? InkGlyphCheck : InkGlyphUnknown,
        nfc_magic_protocols_get_name(instance->protocol),
        NULL,
        NULL);
    char* line1 = model->message.line1;
    char* line2 = model->message.line2;

    switch(instance->protocol) {
    case NfcMagicProtocolClassic:
        magic_model_set_message(
            model,
            InkGlyphUnknown,
            "MIFARE Classic",
            "Maybe an ordinary card:",
            "only a write can tell");
        break;
    case NfcMagicProtocolUscuidUlNotDetected:
        magic_model_set_message(
            model, InkGlyphUnknown, "Ultralight", "Its type is unknown:", "only a write can tell");
        break;
    case NfcMagicProtocolIso15693:
        nfc_magic_scene_magic_info_set_iso15693(instance, model);
        break;
    case NfcMagicProtocolGen1:
        if(instance->gen1_uid_len) {
            snprintf(line1, MAGIC_TEXT_SIZE, "%u-byte UID", instance->gen1_uid_len);
        }
        break;
    case NfcMagicProtocolGen2: {
        const char* detail = gen2_type_get_detail(instance->gen2_type);
        if(detail) strlcpy(line1, detail, MAGIC_TEXT_SIZE);
        break;
    }
    case NfcMagicProtocolGen4:
        snprintf(
            line1,
            MAGIC_TEXT_SIZE,
            "as %s",
            gen4_get_configuration_name(&instance->gen4_data->config));
        snprintf(
            line2,
            MAGIC_TEXT_SIZE,
            "Revision %02X %02X",
            instance->gen4_data->revision.data[3],
            instance->gen4_data->revision.data[4]);
        break;
    case NfcMagicProtocolUscuidUl:
        strlcpy(line1, uscuid_ul_get_variant_name(&instance->uscuid_ul_data), MAGIC_TEXT_SIZE);
        if(instance->uscuid_ul_data.is_uscuid_ul) {
            const UscuidUlWakeup wakeup = instance->uscuid_ul_data.wakeup;
            strlcpy(
                line2,
                (wakeup == UscuidUlWakeupA) ? "Backdoor 0x40" :
                (wakeup == UscuidUlWakeupB) ? "Backdoor 0x20" :
                                              "Told by its ATS",
                MAGIC_TEXT_SIZE);
        }
        break;
    default:
        break;
    }

    NfcMagicPluginId next_plugin;
    NfcMagicScene next_scene;
    model->left = "Back";
    model->ok = "Again";
    if(nfc_magic_scene_magic_info_get_next(instance, &next_plugin, &next_scene)) {
        model->right = "More";
    }
    nfc_magic_app_show_screen(instance);
}

bool nfc_magic_scene_magic_info_on_event(void* context, SceneManagerEvent event) {
    NfcMagicApp* instance = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom) {
        NfcMagicPluginId next_plugin;
        NfcMagicScene next_scene;
        if(event.event == MagicViewEventOk) {
            consumed = scene_manager_previous_scene(instance->scene_manager);
        } else if(
            event.event == MagicViewEventRight &&
            nfc_magic_scene_magic_info_get_next(instance, &next_plugin, &next_scene)) {
            if(nfc_magic_app_load_plugin(instance, next_plugin)) {
                scene_manager_next_scene(instance->scene_manager, next_scene);
            }
            consumed = true;
        }
    } else if(event.type == SceneManagerEventTypeBack) {
        nfc_magic_app_switch_to_start(instance);
        consumed = true;
    }
    return consumed;
}

void nfc_magic_scene_magic_info_on_exit(void* context) {
    UNUSED(context);
}
