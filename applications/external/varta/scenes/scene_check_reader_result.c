#include "../varta_app.h"

// Nothing was concluded, so no padlock may appear. Spelled once because it is both the
// Unknown row and the fallback, and a screen described in two places drifts in one of them.
static const VartaResultText varta_result_undecodable = {
    InkGlyphUnknown,
    "Can't decode",
    "See More"};

// Every case named, so a verdict added later is a -Wswitch warning rather than a row that
// silently drifts apart.
static VartaResultText varta_app_scene_check_reader_result_text(VartaReaderVerdict verdict) {
    switch(verdict) {
    case VartaReaderVarta:
        // Varta's password is the same on every reader and every key, so printing it is not a
        // finding - naming the scheme is. It is on the More screen.
        return (VartaResultText){InkGlyphCheck, "Varta reader", "Protected mode"};
    case VartaReaderOther:
        // The length cannot tell a passworded read from a plain write - both are 38 bits, and
        // the lock bit this checks is a data bit in a write. The password shown above this may be
        // a word that reader writes into tags, which matters because this app writes passwords.
        return (VartaResultText){InkGlyphLock, "Other scheme", "May be a write"};
    case VartaReaderQuiet:
        // No open padlock anywhere in this table: the verdict that would have earned one was
        // withdrawn because nothing here can measure it. The words claim as little as the
        // mark: not that a reader said nothing - a frame chopped by poor coupling lands
        // here - and not that a carrier was present, since one stray in-band stall is enough
        // to rule out "No reader".
        return (
            VartaResultText){InkGlyphUnknown, "Nothing read", "No command this\napp could parse"};
    case VartaReaderUnknown:
        return varta_result_undecodable;
    case VartaReaderNoField:
        return (VartaResultText){InkGlyphUnknown, "No reader", "Hold it on a reader"};
    }

    return varta_result_undecodable;
}

void varta_app_scene_check_reader_result_on_enter(void* context) {
    VartaApp* app = context;

    const bool first =
        scene_manager_get_scene_state(app->scene_manager, VartaAppSceneCheckReaderResult) == 0;
    scene_manager_set_scene_state(app->scene_manager, VartaAppSceneCheckReaderResult, 1);

    const VartaReaderResult* heard = &app->reader_result;
    const VartaResultText text = varta_app_scene_check_reader_result_text(heard->verdict);

    VartaResult result = {
        .header = "Reader",
        .glyph = text.glyph,
        .title = text.title,
        .left = {"Back", VartaAppCustomEventExit},
        .ok = {"Again", VartaAppCustomEventRetry},
        .right = {"More", VartaAppCustomEventMore},
    };

    if(heard->verdict == VartaReaderOther) {
        // Anything but Varta's exact command, so the password is worth reading. It takes the first
        // line, which leaves this verdict one line of detail.
        snprintf(
            result.detail,
            sizeof(result.detail),
            "%08lX\n%s",
            (unsigned long)heard->password,
            text.detail);
    } else {
        strlcpy(result.detail, text.detail, sizeof(result.detail));
    }

    const bool decoded = varta_reader_decoded(heard);

    if(decoded && !varta_reader_confirmed(heard)) {
        // Said plainly, because nothing else on this screen would show it: without agreement the
        // verdict could be one lucky frame of noise that happened to carry a legal opcode. So it
        // does not get the mark of a settled one either.
        result.glyph = InkGlyphUnknown;
        snprintf(
            result.info,
            sizeof(result.info),
            "Unconfirmed: %u/%u",
            heard->agreed,
            VARTA_READER_FRAMES_AGREE);
    } else if(!decoded && heard->verdict != VartaReaderNoField) {
        // With no whole frame heard, this against VARTA_READER_QUIET_BURST is what settled the
        // verdict, so someone who disbelieves it has the number. Only where nothing decoded: a
        // confirmed read has its answer in the verdict. Not for NoField either, where gaps == 0
        // is one of the gates and so this is 0 by construction - a number that cannot vary is not
        // evidence.
        snprintf(
            result.info,
            sizeof(result.info),
            "In-band run: %u%s",
            heard->symbol_burst,
            heard->symbol_burst_capped ? "+" : "");
    }

    varta_result_view_set(app->result_view, &result);

    if(first) {
        // The success chime only for a verdict that earned it. A single frame that happened to
        // decode sounds exactly like six agreeing ones otherwise.
        const bool sure = heard->verdict == VartaReaderVarta && varta_reader_confirmed(heard);

        notification_message(
            app->notifications, sure ? &sequence_success : &sequence_blink_blue_100);
    }

    view_dispatcher_switch_to_view(app->view_dispatcher, VartaAppViewResult);
}

bool varta_app_scene_check_reader_result_on_event(void* context, SceneManagerEvent event) {
    VartaApp* app = context;

    // Past the listening scene, not into it: it starts a run on entry, so the plain back key
    // would otherwise be indistinguishable from Again.
    const bool leaving =
        event.type == SceneManagerEventTypeBack ||
        (event.type == SceneManagerEventTypeCustom && event.event == VartaAppCustomEventExit);

    if(leaving) {
        scene_manager_search_and_switch_to_previous_scene(app->scene_manager, VartaAppSceneStart);
        return true;
    }

    if(event.type != SceneManagerEventTypeCustom) return false;

    if(event.event == VartaAppCustomEventRetry) {
        scene_manager_previous_scene(app->scene_manager);
        return true;
    }

    if(event.event == VartaAppCustomEventMore) {
        scene_manager_next_scene(app->scene_manager, VartaAppSceneCheckReaderFrame);
        return true;
    }

    return false;
}

void varta_app_scene_check_reader_result_on_exit(void* context) {
    UNUSED(context);
}
