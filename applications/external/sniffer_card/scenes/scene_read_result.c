#include "../sniffer_card_app.h"

static SnifferCardResultRow* sniffer_card_app_scene_read_result_add_row(
    SnifferCardResult* result,
    InkGlyph glyph,
    const char* label) {
    furi_check(result->row_count < COUNT_OF(result->rows));

    SnifferCardResultRow* row = &result->rows[result->row_count++];
    row->glyph = glyph;
    strlcpy(row->label, label, sizeof(row->label));

    return row;
}

/** Spell out what was read: the counts, any warning, then the captures as a table.
 *
 * Each row carries its tag nonce. Sector and key type are not enough to tell two captures apart -
 * a reader working one sector produces a column of identical-looking rows, and a reader that
 * tries several keys against that sector, real and not, produces them with different keys behind
 * them. The nonce is what differs, and it is also what shows the list is not repeating itself.
 *
 * The UID is a row of its own rather than a column, because every capture of one read normally
 * shares it - and when it does not, because the card was reprogrammed between taps, a change of
 * UID is worth more than repeating thirty-two identical bits down the side.
 */
static void sniffer_card_app_scene_read_result_list(
    const SnifferCardApp* app,
    const SnifferCardNonceLogResult* pairs,
    SnifferCardResult* result) {
    snprintf(
        result->header,
        sizeof(result->header),
        "%u capture%s",
        app->trace_count,
        app->trace_count == 1 ? "" : "s");

    if(pairs->pairs_written > 0) {
        snprintf(
            result->info,
            sizeof(result->info),
            "%u new pair%s",
            pairs->pairs_written,
            pairs->pairs_written == 1 ? "" : "s");
    } else if(pairs->pairs_duplicate > 0) {
        // Said as a state rather than as a zero, because "0 new pairs" read as a failure.
        snprintf(
            result->info,
            sizeof(result->info),
            "%u pair%s in log",
            pairs->pairs_duplicate,
            pairs->pairs_duplicate == 1 ? "" : "s");
    } else {
        strlcpy(result->info, "No pairs yet", sizeof(result->info));
    }

    if(app->read_truncated) {
        // Captures were left on the card. Said before the unpaired advice, because the fix is
        // the opposite one: read again rather than tap a reader again.
        sniffer_card_app_scene_read_result_add_row(
            result, InkGlyphUnknown, "Cut short, read again");
    }

    if(pairs->log_unchecked) {
        // The counts above were worked out without seeing the log, so "new" is a guess.
        sniffer_card_app_scene_read_result_add_row(
            result, InkGlyphUnknown, "Log unread, may repeat");
    }

    if(pairs->traces_unpaired > 0) {
        // The one shortfall another tap on the reader fixes: a capture whose key nothing else
        // here shares cannot be cracked, however good it is. Not advised after a read that broke
        // off: the tap could overwrite captures still on the card, the missing half among them.
        SnifferCardResultRow* row =
            sniffer_card_app_scene_read_result_add_row(result, InkGlyphUnknown, "");
        snprintf(
            row->label,
            sizeof(row->label),
            app->read_truncated ? "%u unpaired" : "%u unpaired, tap again",
            pairs->traces_unpaired);
    }

    if(pairs->pairs_written > 0 && pairs->pairs_duplicate > 0) {
        // The header has room for the new pairs only.
        SnifferCardResultRow* row =
            sniffer_card_app_scene_read_result_add_row(result, InkGlyphNone, "Already in log");
        snprintf(
            row->value,
            sizeof(row->value),
            "%u pair%s",
            pairs->pairs_duplicate,
            pairs->pairs_duplicate == 1 ? "" : "s");
    }

    uint32_t shown_cuid = 0;

    for(size_t i = 0; i < app->trace_count; i++) {
        const SnifferTrace* trace = &app->traces[i];
        const uint32_t cuid = sniffer_trace_get_cuid(trace);

        if(i == 0 || cuid != shown_cuid) {
            SnifferCardResultRow* row =
                sniffer_card_app_scene_read_result_add_row(result, InkGlyphNone, "UID");
            snprintf(row->value, sizeof(row->value), "%08lX", cuid);
            shown_cuid = cuid;
        }

        SnifferCardResultRow* row =
            sniffer_card_app_scene_read_result_add_row(result, InkGlyphNone, "");
        snprintf(
            row->label,
            sizeof(row->label),
            "Sec %u, key %c",
            sniffer_trace_get_sector(trace),
            trace->key_type == SNIFFER_CARD_AUTH_KEY_A ? 'A' : 'B');
        snprintf(row->value, sizeof(row->value), "%08lX", trace->nt);
    }
}

void sniffer_card_app_scene_read_result_on_enter(void* context) {
    SnifferCardApp* app = context;

    // On the heap: room for every row is about 1 KB, and the log is read below this frame.
    SnifferCardResult* result = malloc(sizeof(SnifferCardResult));
    result->left = (SnifferCardResultKey){"Back", SnifferCardAppCustomEventExit};

    const SnifferCardResultKey retry = {"Retry", SnifferCardAppCustomEventRetry};

    if(app->result != SnifferCardPollerResultSuccess) {
        // Two reasons a tag is not one of these cards, and they call for different cards: one is
        // not a Classic at all, the other is an ordinary Classic. Saying "does not answer an
        // unauthenticated read" about an Ultralight is simply false - it does answer, which is
        // why the SAK is tested first.
        strlcpy(result->header, "Read", sizeof(result->header));
        result->glyph = InkGlyphCross;
        strlcpy(result->title, "Not a sniffer card", sizeof(result->title));
        strlcpy(
            result->detail,
            app->result == SnifferCardPollerResultNotClassic ? SNIFFER_CARD_TEXT_NOT_CLASSIC :
                                                               SNIFFER_CARD_TEXT_NOT_SNIFFER,
            sizeof(result->detail));
        result->ok = retry;
    } else if(app->trace_count == 0) {
        // A read that broke off has left captures on the card unread, and the usual advice -
        // go and collect more - would overwrite them, since the card keeps captures only until
        // the next reader writes over them. The app's own misreading would be what destroys the
        // evidence, so a truncated read must never reach that sentence.
        const bool truncated = app->read_truncated;
        strlcpy(result->header, "Read", sizeof(result->header));
        result->glyph = InkGlyphUnknown;
        strlcpy(
            result->title,
            truncated ? "Read cut short" : "Nothing captured",
            sizeof(result->title));
        strlcpy(
            result->detail,
            truncated ? "Hold it still and retry.\nDo not tap the reader" :
                        "Hold it on a reader 2-3\ntimes, then read again",
            sizeof(result->detail));
        result->ok = retry;
    } else {
        SnifferCardNonceLogResult pairs;
        sniffer_card_nonce_log_count(app->traces, app->trace_count, &pairs);
        sniffer_card_app_scene_read_result_list(app, &pairs, result);

        // Saving is only offered when there is something to save. With everything already in the
        // log the useful move is the next one, so the key becomes that instead of a Save that
        // would report "nothing new to add" - and when there is nothing to run either, reading
        // again is what is left for OK.
        if(pairs.pairs_written > 0) {
            result->ok = (SnifferCardResultKey){"Save", SnifferCardAppCustomEventSaveNonces};
        } else if(pairs.pairs_duplicate > 0 && app->mfkey_installed) {
            result->ok = (SnifferCardResultKey){"MFKey", SnifferCardAppCustomEventRunMfkey};
        }

        if(result->ok.label) {
            result->right = retry;
        } else {
            result->ok = retry;
        }
    }

    sniffer_card_result_view_set(app->result_view, result);
    free(result);

    view_dispatcher_switch_to_view(app->view_dispatcher, SnifferCardAppViewResult);
}

bool sniffer_card_app_scene_read_result_on_event(void* context, SceneManagerEvent event) {
    SnifferCardApp* app = context;

    // Back leaves for the menu rather than falling into the read screen behind this one. Landing
    // there would silently start another read, which is not what Back means anywhere else - and
    // it would leave the explicit Retry key with nothing of its own to do.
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
        // Back to the read screen rather than forward to another copy of it, so a run of retries
        // does not grow the scene stack.
        scene_manager_previous_scene(app->scene_manager);
        return true;
    }

    if(event.event == SnifferCardAppCustomEventSaveNonces) {
        scene_manager_next_scene(app->scene_manager, SnifferCardAppSceneSaved);
        return true;
    }

    if(event.event == SnifferCardAppCustomEventRunMfkey) {
        sniffer_card_app_run_mfkey(app);
        return true;
    }

    return false;
}

void sniffer_card_app_scene_read_result_on_exit(void* context) {
    UNUSED(context);
}
