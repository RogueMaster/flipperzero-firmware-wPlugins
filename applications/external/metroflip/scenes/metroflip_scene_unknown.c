#include "../metroflip_i.h"
#include <dolphin/dolphin.h>
#include "../api/metroflip/metroflip_api.h"
#include <nfc/nfc_device.h>

extern const Icon I_Cross_10x10;
extern const Icon I_Cross1_10x10;
extern const Icon I_Cross2_10x10;
extern const Icon I_Cross3_10x10;

#define TAG "Metroflip:Scene:UnknownCard"

void metroflip_scene_unknown_on_enter(void* context) {
    Metroflip* app = context;

    dolphin_deed(DolphinDeedNfcReadSuccess);

    FURI_LOG_I(TAG, "ct 2 %s", app->card_type ? app->card_type : "NULL");

    View* view = metroflip_card_view_alloc(app);
    metroflip_card_view_set_title(view, app->keys_needed ? "Keys Needed" : "Unsupported");
    metroflip_card_view_set_icon(view, &I_Cross_10x10);
    metroflip_card_view_set_icon_animation(
        view, &I_Cross1_10x10, &I_Cross2_10x10, &I_Cross3_10x10);

    uint8_t p = metroflip_card_view_add_page(view, "");

    if(app->keys_needed && app->mfc_card_type != CARD_TYPE_UNKNOWN) {
        const char* text = card_type_get_popup_text(app->mfc_card_type);
        char name[METROFLIP_CARD_VIEW_VALUE_LEN];
        strlcpy(name, text, MIN(strcspn(text, "\n") + 1, sizeof(name)));
        metroflip_card_view_add_field(view, p, "Detected", name, false);
    } else if(app->card_type && app->card_type[0] != '\0') {
        metroflip_card_view_add_field(view, p, "Detected", app->card_type, false);
    }

    if(app->protocol < NfcProtocolNum) {
        metroflip_card_view_add_field(
            view, p, "Protocol", nfc_device_get_protocol_name(app->protocol), false);
    }

    const char* status = "Not supported";
    if(app->keys_needed) {
        status = "Keys needed";
    } else if(app->card_type && strcmp(app->card_type, "Unknown Card") != 0) {
        status = "Locked"; // a known card, but its data can not be read
    }
    metroflip_card_view_add_field(view, p, "Status", status, true);

    if(app->keys_needed) {
        // Without a header, so that all three can be seen at once. The NFC app only keeps the keys
        // of a card when it is saved there
        uint8_t p1 = metroflip_card_view_add_page(view, "");
        metroflip_card_view_add_field(view, p1, "", "1. Read it in the NFC app", false);
        metroflip_card_view_add_field(view, p1, "", "2. Find all keys and save it", false);
        metroflip_card_view_add_field(view, p1, "", "3. Scan it here again", false);
        metroflip_card_view_add_field(view, p1, "Guide", "flipper.wiki/mifareclassic", false);
        metroflip_card_view_set_nfc_app(view, true);
    }

    uint8_t p2 = metroflip_card_view_add_page(view, "Report This Card");
    metroflip_card_view_add_field(view, p2, "GitHub", "luu176/Metroflip", false);
    metroflip_card_view_add_field(view, p2, "Section", "/issues", false);
    if(app->is_desfire) {
        const MfDesfireData* data = nfc_device_get_data(app->nfc_device, NfcProtocolMfDesfire);
        for(size_t i = 0; i < simple_array_get_count(data->application_ids); i++) {
            const MfDesfireApplicationId* id = simple_array_cget(data->application_ids, i);
            char text[2 * sizeof(id->data) + 1];
            uid_to_string(id->data, sizeof(id->data), text, sizeof(text));
            metroflip_card_view_add_field(view, p2, "Application", text, false);
        }
    }

    if(app->protocol == NfcProtocolIso14443_4a && app->hist_bytes_count) {
        char text[METROFLIP_CARD_VIEW_VALUE_LEN];
        uid_to_string(app->hist_bytes, app->hist_bytes_count, text, sizeof(text));
        metroflip_card_view_add_field(view, p2, "Historical Bytes", text, false);
    }
    if(!furi_string_empty(app->calypso_file_data)) {
        metroflip_card_view_add_field(view, p2, "", "Save it to attach the file", false);
        metroflip_card_view_set_save(view, true);
    }

    metroflip_card_view_show(app);
}

bool metroflip_scene_unknown_on_event(void* context, SceneManagerEvent event) {
    Metroflip* app = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom) {
        if(event.event == MetroflipCustomEventTick) {
            metroflip_card_view_tick(app);
            consumed = true;
        } else if(event.event == MetroflipCustomEventSaveRequest) {
            scene_manager_next_scene(app->scene_manager, MetroflipSceneSave);
            consumed = true;
        }
    } else if(event.type == SceneManagerEventTypeBack) {
        scene_manager_search_and_switch_to_previous_scene(app->scene_manager, MetroflipSceneStart);
        consumed = true;
    }
    return consumed;
}

void metroflip_scene_unknown_on_exit(void* context) {
    Metroflip* app = context;
    // The next card needs the memory of these pages
    metroflip_card_view_free(app);
}
