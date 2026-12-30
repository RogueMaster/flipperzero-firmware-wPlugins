#include "../../nfc_magic_app_i.h"

// The per-block "which blocks didn't write/clear" list for an ISO15693 partial clone/wipe, reached
// via "Details" on the result. The other families' is the PartialDetails scene.

// Opens one entry on the page: a blank line first unless it is the first thing there, then its
// bullet. The block list's label and every note open this way, so the page's format is one rule.
static void nfc_magic_scene_iso15693_partial_details_begin_note(FuriString* message) {
    if(furi_string_size(message) > 0) furi_string_cat_str(message, "\n\n");
    furi_string_cat_str(message, "- ");
}

void nfc_magic_scene_iso15693_partial_details_on_enter(void* context) {
    NfcMagicApp* instance = context;
    Widget* widget = instance->widget;
    const Iso15693PollerResult* result = &instance->iso15693_result;

    const bool wipe_mode = (instance->iso15693_mode == NfcMagicIso15693ModeWipe);
    // Bound the list at the cut, for the reason pass_truncated gives: on a clone the bitmap holds two
    // different things at two different addresses, and only the group below the cut is a fact about the
    // card. Listing them together would name the back-filled group as refusals. A cut wipe records
    // nothing above its cut, so the bound is inert there -- applied in both modes anyway, because a
    // rule that holds in one and is inert in the other beats a mode test.
    // Zero suppresses the list, its label included.
    const uint16_t list_upto = result->pass_truncated ? result->cut_block :
                                                        (uint16_t)ISO15693_POLLER_MAX_BLOCKS;
    // Whether the listed blocks are merely EMPTY ones past the card's physical capacity (nothing lost)
    // has to be decided from the capacity facts, not from the reason code: a Partial can consist purely
    // of an empty capacity tail plus a gen1 / AFI-DSFID caveat, and in that state over_capacity
    // only survived because the failures were a confirmed contiguous top tail. Calling those blocks
    // "not written" with no softening would overstate the damage on a clone that lost nothing.
    const bool only_empty_tail = (result->failed_count == 0) && (result->over_capacity > 0);
    // One title whatever the page holds: its notes are independent of one another, and each opens
    // with its own label.
    const char* title = wipe_mode ? "Wipe notes" : "Clone notes";
    widget_add_string_element(widget, 0, 0, AlignLeft, AlignTop, FontPrimary, title);

    FuriString* message = furi_string_alloc();
    // The label appears only with the first listed block: a partial can have none, when its only problem is
    // the gen1 data loss, a rejected AFI/DSFID, or a cut that happened before anything was refused. So it
    // isn't decided from failed_count, which on a cut run includes every unattempted block above the cut.
    //
    // Empty top blocks are past the card's physical capacity and lost nothing, so they are labelled
    // as not fitting rather than as failures. ("The card is too small" is reserved for the partial
    // screen, where data IS lost.)
    //
    // The bound is list_upto, never blocks_total: a gen1 clone's blocks_total excludes the skipped
    // backdoor blocks (56/57/62/63) and a wipe's stops at the highest block proven present, yet
    // failures are recorded at their TRUE block index, which can exceed either. Unused bits are 0,
    // so on an uncut run scanning the whole bitmap prints only real failures, each at its true
    // index.
    for(uint16_t i = 0; i < list_upto; i++) {
        if(!(result->failed_bitmap[i / 8] & (1u << (i % 8)))) continue;
        if(furi_string_empty(message)) {
            nfc_magic_scene_iso15693_partial_details_begin_note(message);
            furi_string_cat_str(
                message,
                only_empty_tail ? "Didn't fit on the card: " :
                wipe_mode       ? "Blocks not cleared: " :
                                  "Blocks not written: ");
        }
        furi_string_cat_printf(message, "%u ", i);
    }
    // Separate the caveats from whatever precedes them, but don't open with a blank line when there is
    // no block list above (the notes-only case).
    if(result->pass_truncated) {
        // The blocks above the cut are the ones the list above deliberately excludes, which is exactly
        // why they need saying here. This is also the only route to that fact on the UID-changed
        // screen, whose reason code pre-empts the partial one, and the only place either summary's
        // count can be qualified.
        nfc_magic_scene_iso15693_partial_details_begin_note(message);
        // The cut index, never blocks_total: this is a claim about which blocks were TRIED, and
        // blocks_total is a COUNT, one past the highest block that answered. It leaves out the
        // trailing run the tail-drop discards, which was attempted -- three writes and a read each
        // -- and below the claim that run can be most of the sweep: a card claiming 200 while
        // holding 10, cut at block 150, would say "time limit at block 10" about the 140 blocks
        // between that were attempted and answered nothing (the header's example at cut_block).
        if(wipe_mode) {
            // Which side of the claim the cut lands on changes what is true, so it changes the
            // sentence. The sweep runs past the advertised count deliberately, so "of the N this card
            // claims" is only a frame when the cut is actually inside it.
            // STRICT <, and the boundary is why: blocks_advertised is a COUNT and cut_block is an INDEX,
            // so at equality the claimed blocks are 0..N-1 and the cut sits at index N -- the first block
            // PAST the claim. "at block N of the N this card claims" would name an index that is not one
            // of the N, and read as a completed fraction on the one boundary where the sweep was cut.
            if(result->cut_block < result->blocks_advertised) {
                furi_string_cat_printf(
                    message,
                    "Sweep hit its time limit at block %u of the %u this card claims. Blocks above "
                    "that were never attempted and may still hold data.",
                    result->cut_block,
                    result->blocks_advertised);
            } else {
                furi_string_cat_printf(
                    message,
                    "Sweep hit its time limit at block %u, past the %u this card claims. Every "
                    "claimed block was attempted; anything above the cut was not.",
                    result->cut_block,
                    result->blocks_advertised);
            }
        } else {
            // A clone has no advertised count to measure against -- its denominator is the source -- so
            // it states the cut alone. What re-running can do is the shared clause below; it is the same
            // answer in both modes.
            furi_string_cat_printf(
                message,
                "Clone hit its time limit at block %u. Blocks from there up were never sent to the "
                "card -- they are counted as not written, but the card did not refuse them.",
                result->cut_block);
        }
        // What Retry can and cannot do, said once for both modes -- see pass_truncated for why a re-run
        // is not a promise. The wording therefore may not claim a retry succeeds: the Retry button
        // already implies it, and this is the only place that can qualify it.
        furi_string_cat_str(
            message,
            "\nRetrying may get further, but the limit is a time budget rather than a position: if it "
            "stops at the same block, the card is too slow to finish in one pass rather than refusing.");
    }
    if(wipe_mode && !result->uid_verified) {
        // WipeComplete says it on its own screen, and has no Details
        nfc_magic_scene_iso15693_partial_details_begin_note(message);
        furi_string_cat_str(
            message, "UID not checked again: the card did not answer after the wipe.");
    }
    if(result->left_alone) {
        nfc_magic_scene_iso15693_partial_details_begin_note(message);
        furi_string_cat_printf(
            message,
            "%u of the blocks 56, 57, 62 and 63 can't be read and were left alone: on a Gen 1 card they "
            "are its UID.",
            result->left_alone);
    }
    if(result->gen1_blocks_skipped) {
        // Only where the file reached those blocks; see gen1_blocks_skipped.
        nfc_magic_scene_iso15693_partial_details_begin_note(message);
        furi_string_cat_str(
            message,
            result->gen1_data_lost ?
                "Gen 1: blocks 56, 57, 62 and 63 make up the card's UID, so what the file has in "
                "them is not on the card." :
                "Gen 1: blocks 56, 57, 62 and 63 make up the card's UID, not file data.");
    }
    if(result->residue_found) {
        nfc_magic_scene_iso15693_partial_details_begin_note(message);
        furi_string_cat_printf(
            message,
            "Blocks %u-%u are readable and still hold non-zero data that was on the card before. "
            "Only the blocks from the file were written. To clear the rest, use 'Wipe' first then "
            "'Write' again.",
            result->residue_first,
            result->residue_last);
    }
    if(result->holds_more) {
        nfc_magic_scene_iso15693_partial_details_begin_note(message);
        // "The same as the file" only when the two numbers are equal. Not "configured to match": that
        // claims this app set the count, and only the gen2 CFG frame does, only on a magic card. A
        // non-magic tag already wearing the file's UID, and a gen1 clone, both reach here with a count
        // nothing here wrote.
        const uint16_t held = (uint16_t)(result->survey_top + 1);
        const bool same = result->card_blocks == result->file_blocks;
        furi_string_cat_printf(
            message,
            "The card reports %u blocks%s but holds %u, and still answers individual reads to those "
            "higher blocks. Some readers may detect this.",
            result->card_blocks,
            same ? ", the same as the file," : "",
            held);
    }
    if(result->memory_differs || result->ic_ref_differs) {
        // Both sides, and only the halves that moved.
        const bool both = result->memory_differs && result->ic_ref_differs;
        nfc_magic_scene_iso15693_partial_details_begin_note(message);
        furi_string_cat_str(message, "The file says ");
        if(result->memory_differs)
            furi_string_cat_printf(message, "%u blocks", result->file_blocks);
        if(both) furi_string_cat_str(message, " and ");
        if(result->ic_ref_differs)
            furi_string_cat_printf(message, "IC ref %02X", result->file_ic_ref);
        furi_string_cat_str(message, ". This card reports ");
        if(result->memory_differs)
            furi_string_cat_printf(message, "%u blocks", result->card_blocks);
        if(both) furi_string_cat_str(message, " and ");
        if(result->ic_ref_differs)
            furi_string_cat_printf(message, "IC ref %02X", result->card_ic_ref);
        furi_string_cat_str(
            message,
            ". Some readers may detect this. Only a Gen 2 card can be told what to report, and the "
            "app leaves that alone on one with 8 blocks. For a closer copy use another Gen 2 card, "
            "or one that already matches.");
    }
    if(result->afi_failed || result->dsfid_failed) {
        nfc_magic_scene_iso15693_partial_details_begin_note(message);
        furi_string_cat_printf(
            message,
            "%s: the card doesn't show the file's value.",
            !result->dsfid_failed ? "AFI" :
            !result->afi_failed   ? "DSFID" :
                                    "AFI and DSFID");
    }
    widget_add_text_scroll_element(widget, 0, 13, 128, 51, furi_string_get_cstr(message));
    furi_string_free(message);

    view_dispatcher_switch_to_view(instance->view_dispatcher, NfcMagicAppViewWidget);
}

bool nfc_magic_scene_iso15693_partial_details_on_event(void* context, SceneManagerEvent event) {
    NfcMagicApp* instance = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeBack) {
        consumed = scene_manager_previous_scene(instance->scene_manager);
    }
    return consumed;
}

void nfc_magic_scene_iso15693_partial_details_on_exit(void* context) {
    NfcMagicApp* instance = context;
    widget_reset(instance->widget);
}
