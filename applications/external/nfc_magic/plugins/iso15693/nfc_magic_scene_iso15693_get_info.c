#include "../../nfc_magic_app_i.h"
#include "../../magic/protocols/iso15693/iso15693_poller.h"

static void nfc_magic_iso15693_get_info_poller_callback(Iso15693PollerEvent event, void* context) {
    NfcMagicApp* instance = context;

    if(event == Iso15693PollerEventSuccess) {
        // On success, send a custom event to the scene manager to transition
        view_dispatcher_send_custom_event(
            instance->view_dispatcher, NfcMagicCustomEventIso15693CardDetected);
    } else if(event == Iso15693PollerEventCardLost) {
        // Info mode only ever emits Success or CardLost (never a write outcome). CardLost here means
        // no card activated within the poller's retry budget.
        view_dispatcher_send_custom_event(
            instance->view_dispatcher, NfcMagicCustomEventIso15693CardDetectFailed);
    }
    // Any other event is not expected in Info mode and is intentionally ignored.
}

void nfc_magic_scene_iso15693_get_info_on_enter(void* context) {
    NfcMagicApp* app = context;

    nfc_magic_app_show_card_search(app, false);

    // Allocate the poller here (not at app startup) so it doesn't hold the shared Nfc's
    // config across the scanner's run. Freed in on_exit.
    app->iso15693_poller = iso15693_poller_alloc(app->nfc);
    iso15693_poller_start(app->iso15693_poller, nfc_magic_iso15693_get_info_poller_callback, app);
    nfc_magic_app_blink_start(app);
}

bool nfc_magic_scene_iso15693_get_info_on_event(void* context, SceneManagerEvent event) {
    NfcMagicApp* app = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom) {
        if(event.event == NfcMagicCustomEventIso15693CardDetected) {
            // Keep the read result in the app so the info scene still has it after the
            // poller is freed in on_exit.
            iso15693_3_copy(app->iso15693_data, iso15693_poller_get_data(app->iso15693_poller));
            iso15693_poller_get_result(app->iso15693_poller, &app->iso15693_result);
            scene_manager_next_scene(app->scene_manager, NfcMagicSceneIso15693Info);
            consumed = true;
        } else if(event.event == NfcMagicCustomEventIso15693CardDetectFailed) {
            nfc_magic_app_show_fail(app, NfcMagicFailReasonNoNfcV);
            consumed = true;
        }
    }

    return consumed;
}

void nfc_magic_scene_iso15693_get_info_on_exit(void* context) {
    NfcMagicApp* app = context;

    iso15693_poller_stop(app->iso15693_poller);
    iso15693_poller_free(app->iso15693_poller);
    app->iso15693_poller = NULL;
    nfc_magic_app_blink_stop(app);
}
