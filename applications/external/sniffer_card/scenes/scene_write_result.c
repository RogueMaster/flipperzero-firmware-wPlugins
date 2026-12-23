#include "../sniffer_card_app.h"

/** What to say about each way the write can end.
 *
 * One table rather than a chain of branches, because every row needs the same decisions - mark,
 * headline, explanation, and whether going on from here makes any sense - and a chain lets one
 * of those go missing for one outcome without anything noticing.
 */
static const struct {
    SnifferCardPollerResult result;
    InkGlyph glyph;
    const char* title;
    const char* detail;
    bool can_continue;
} sniffer_card_write_outcomes[] = {
    {SnifferCardPollerResultSuccess,
     InkGlyphCheck,
     "UID set",
     "The card now answers\nas the original",
     true},
    // Text built at the screen rather than stored here, because the useful thing to say is both
    // lengths - which card you are holding and which UID you picked. See the NULL case below.
    {SnifferCardPollerResultUidLenMismatch, InkGlyphCross, "Wrong sniffer card", NULL, false},
    {SnifferCardPollerResultWriteMismatch,
     InkGlyphCross,
     "Did not take",
     "It still has another UID.\nHold it still and retry",
     false},
    // Worth going on from: the write itself reported success and only the read-back is missing,
    // which is what a card lifted off the Flipper too early looks like. It may well have worked,
    // so Done is offered beside Retry.
    {SnifferCardPollerResultWriteUnverified,
     InkGlyphUnknown,
     "Not confirmed",
     "No answer to the check.\nMay still have worked",
     true},
    // The write never issues a trace read, so it cannot know whether the tag would answer one.
    // All it has is the SAK, and that is what the text says.
    {SnifferCardPollerResultNotClassic,
     InkGlyphCross,
     "Not a sniffer card",
     SNIFFER_CARD_TEXT_NOT_CLASSIC,
     false},
    // Produced by a trace read rather than a write, so it cannot land here - listed so the table
    // covers the enum and the check below stays true.
    {SnifferCardPollerResultNotSniffer,
     InkGlyphCross,
     "Not a sniffer card",
     SNIFFER_CARD_TEXT_NOT_SNIFFER,
     false},
    {SnifferCardPollerResultError,
     InkGlyphCross,
     "Failed",
     "The write broke off.\nHold it still and retry",
     false},
    // Never a real outcome - the screen is only entered once a session has a verdict - but
    // present so the table covers every value and the static assert below can say so.
    {SnifferCardPollerResultWaiting, InkGlyphCross, "Failed", "No result from the card", false},
};

// The table's whole point is that an outcome cannot go missing unnoticed, and until now the
// lookup fell off the end into the last row instead - rendering an unlisted verdict as whatever
// happened to be last. Checked here so a verdict added later fails the build rather than the user.
_Static_assert(
    COUNT_OF(sniffer_card_write_outcomes) == SnifferCardPollerResultNum,
    "every SnifferCardPollerResult needs a row");

void sniffer_card_app_scene_write_result_on_enter(void* context) {
    SnifferCardApp* app = context;

    size_t row = 0;
    while(row < COUNT_OF(sniffer_card_write_outcomes) &&
          sniffer_card_write_outcomes[row].result != app->result) {
        row++;
    }
    furi_check(row < COUNT_OF(sniffer_card_write_outcomes));

    const SnifferCardIdentity* identity = sniffer_card_poller_get_identity(app->poller);

    SnifferCardResult result = {
        .header = "Set UID",
        .glyph = sniffer_card_write_outcomes[row].glyph,
        .left = {"Back", SnifferCardAppCustomEventExit},
    };
    strlcpy(result.title, sniffer_card_write_outcomes[row].title, sizeof(result.title));

    if(app->result == SnifferCardPollerResultSuccess ||
       app->result == SnifferCardPollerResultWriteMismatch) {
        // The UID the card answers as now, read back off it rather than echoed from what was
        // asked for. The other outcomes never got that far.
        sniffer_card_app_uid_text(
            identity->uid, identity->uid_len, result.header, sizeof(result.header));
    }

    if(sniffer_card_write_outcomes[row].detail) {
        strlcpy(result.detail, sniffer_card_write_outcomes[row].detail, sizeof(result.detail));
    } else {
        // Both lengths, because either one alone leaves the user guessing which to change.
        // These cards are a 4-byte or a 7-byte part and cannot be made into the other, so the
        // answer is always to reach for a different card or a different UID.
        snprintf(
            result.detail,
            sizeof(result.detail),
            "It takes a %u-byte UID,\nyou chose %u bytes",
            identity->uid_len,
            app->target.uid_len);
    }

    const SnifferCardResultKey retry = {"Retry", SnifferCardAppCustomEventRetry};

    if(sniffer_card_write_outcomes[row].can_continue) {
        // The card's next stop is a reader, which is nothing this app can take part in, so the
        // job ends at the menu rather than leading anywhere.
        result.ok = (SnifferCardResultKey){"Done", SnifferCardAppCustomEventExit};
        result.right = retry;
    } else {
        result.ok = retry;
    }

    sniffer_card_result_view_set(app->result_view, &result);

    view_dispatcher_switch_to_view(app->view_dispatcher, SnifferCardAppViewResult);
}

bool sniffer_card_app_scene_write_result_on_event(void* context, SceneManagerEvent event) {
    SnifferCardApp* app = context;

    const bool leaving = event.type == SceneManagerEventTypeBack ||
                         (event.type == SceneManagerEventTypeCustom &&
                          event.event == SnifferCardAppCustomEventExit);

    if(leaving) {
        scene_manager_search_and_switch_to_previous_scene(
            app->scene_manager, SnifferCardAppSceneStart);
        return true;
    }

    if(event.type != SceneManagerEventTypeCustom) return false;

    if(event.event == SnifferCardAppCustomEventRetry) {
        scene_manager_previous_scene(app->scene_manager);
        return true;
    }

    return false;
}

void sniffer_card_app_scene_write_result_on_exit(void* context) {
    UNUSED(context);
}
