#include "../sniffer_card_app.h"

void sniffer_card_app_scene_saved_on_enter(void* context) {
    SnifferCardApp* app = context;

    // On the heap: it is about 1 KB, and the log is written below this frame.
    SnifferCardResult* result = malloc(sizeof(SnifferCardResult));

    SnifferCardNonceLogResult log = {0};
    const bool saved = sniffer_card_nonce_log_save(app->traces, app->trace_count, &log);
    const bool have_mfkey = app->mfkey_installed;

    result->glyph = saved ? InkGlyphCheck : InkGlyphCross;
    result->left = (SnifferCardResultKey){"Back", SnifferCardAppCustomEventExit};
    strlcpy(result->header, "MFKey nonce log", sizeof(result->header));

    if(!saved) {
        // Which failure it was, because they call for different things: one is usually a missing
        // or full SD card, the other a write that went wrong once the log was already open.
        strlcpy(result->title, "Not saved", sizeof(result->title));
        strlcpy(
            result->detail,
            log.open_failed ? "Could not open the log.\nCheck the SD card" :
                              "The write failed. The log\nmay be incomplete",
            sizeof(result->detail));

    } else if(log.pairs_written == 0) {
        // Everything this card holds is already waiting for MFKey. Said plainly, because these
        // cards keep their captures until a reader overwrites them, so reading one twice is easy
        // to do by accident and would otherwise look like a failure.
        strlcpy(result->title, "Already saved", sizeof(result->title));
        snprintf(
            result->detail,
            sizeof(result->detail),
            "%u pair%s in the log.\nNothing new to add",
            log.pairs_duplicate,
            log.pairs_duplicate == 1 ? "" : "s");

    } else {
        snprintf(
            result->title,
            sizeof(result->title),
            "%u pair%s saved",
            log.pairs_written,
            log.pairs_written == 1 ? "" : "s");
        // qUnleashed is named either way. On the Flipper a pair takes minutes, and the same work
        // on a PC is seconds - so it is the better option often enough that hiding it behind "no
        // MFKey installed" would be hiding the faster route from the people who have both.
        strlcpy(
            result->detail,
            have_mfkey ? "Run MFKey here, or\nqUnleashed: much faster" :
                         "Recover with MFKey,\nor qUnleashed on a PC",
            sizeof(result->detail));
    }

    // Offered whenever there is anything in the log worth running it on, which includes the case
    // where this read added nothing because the pairs were already there.
    if(have_mfkey && saved) {
        result->ok = (SnifferCardResultKey){"Run MFKey", SnifferCardAppCustomEventRunMfkey};
    }

    notification_message(app->notifications, saved ? &sequence_success : &sequence_error);
    sniffer_card_result_view_set(app->result_view, result);
    free(result);

    view_dispatcher_switch_to_view(app->view_dispatcher, SnifferCardAppViewResult);
}

bool sniffer_card_app_scene_saved_on_event(void* context, SceneManagerEvent event) {
    SnifferCardApp* app = context;

    // The nonces are written and the next step is in another app, so there is nothing left to go
    // back through: Back returns to the menu rather than to the result screen and the read screen
    // under it.
    const bool leaving = event.type == SceneManagerEventTypeBack ||
                         (event.type == SceneManagerEventTypeCustom &&
                          event.event == SnifferCardAppCustomEventExit);

    if(leaving) {
        scene_manager_search_and_switch_to_previous_scene(
            app->scene_manager, SnifferCardAppSceneStart);
        return true;
    }

    if(event.type == SceneManagerEventTypeCustom &&
       event.event == SnifferCardAppCustomEventRunMfkey) {
        sniffer_card_app_run_mfkey(app);
        return true;
    }

    return false;
}

void sniffer_card_app_scene_saved_on_exit(void* context) {
    UNUSED(context);
}
