#include "../filter_scout_i.h"

#define FILTER_SCOUT_INCOMPLETE "but the scan was incomplete"

// The AUTH the reader went straight to, TP's or one the app held all the same, and what the
// guard kept. Scan reader's dump has none of the reader's keys: it never could write
static void filter_scout_scene_detail_tp_auth(FilterScoutApp* app) {
    const ScoutTpResult* tp = &app->rules.tp;
    if(!scout_rules_tp_guarded(&app->rules)) return;
    furi_string_cat_printf(app->text, "Straight to AUTH: block %u, ", tp->block);
    if(tp->auth_us == SCOUT_TP_UNTIMED) {
        furi_string_cat_str(app->text, "over 4 ms after the SAK.\n");
    } else {
        furi_string_cat_printf(
            app->text,
            "%u.%02u ms after the SAK.\n",
            tp->auth_us / 1000U,
            tp->auth_us % 1000U / 10U);
    }
    if(filter_scout_scan_own_dump(app)) {
        furi_string_cat_str(
            app->text, "The reader wrote nothing: this scan left your tag as it was.\n");
    }
}

// What this scan found in a word, for the page's top right: unknown wherever Results shows "?"
static void filter_scout_scene_detail_scan_info(
    const ScoutRules* rules,
    ScoutFilter filter,
    char* info,
    size_t size) {
    if(rules->hits[filter]) {
        snprintf(info, size, "x%u", rules->hits[filter]);
    } else if(
        !scout_rules_conclusive(rules) ||
        !(scout_rules_watched(rules) & SCOUT_FILTER_BIT(filter))) {
        strlcpy(info, "unknown", size);
    } else {
        strlcpy(info, "not seen", size);
    }
}

static const char*
    filter_scout_scene_detail_tag_info(const ScoutTagTest* test, ScoutFilter filter) {
    switch(scout_tag_score(test, filter).outcome) {
    case ScoutTagPass:
        return "passes";
    case ScoutTagCaught:
    case ScoutTagMixed:
        return "caught";
    default:
        return "unknown";
    }
}

// From the results, what this scan found comes first and the article follows it
static void filter_scout_scene_detail_filter_scan(FilterScoutApp* app, ScoutFilter filter) {
    const ScoutRules* rules = &app->rules;
    if(rules->hits[filter]) {
        furi_string_printf(
            app->text, "This reader: x%u in %u polls.\n", rules->hits[filter], rules->polls);
    } else if(scout_rules_verdict(rules) == ScoutVerdictStoppedAtUid) {
        furi_string_set_str(
            app->text, "This reader: unknown. It stopped at the UID, before any filter.\n");
    } else if(scout_rules_unseeable(rules) & SCOUT_FILTER_BIT(filter)) {
        furi_string_set_str(
            app->text, "This reader: unknown. Your firmware can't see this check: update it.\n");
    } else if(!(scout_rules_watched(rules) & SCOUT_FILTER_BIT(filter))) {
        const char* why = "The frame that settles it was not seen: scan again.";
        // Only a pass the reader finished on the dump's keys settles it
        if(filter == ScoutFilterIlOtp2) {
            if(rules->checks && rules->tp.state != ScoutTpOff) {
                why = "The app held every AUTH, for TP, so the reader's pass never ran.";
            } else if(rules->pass_unsure) {
                why = "An AUTH did not go through at +0, or a frame was lost: scan again with "
                      "your tag's dump.";
            } else {
                why = "The reader's pass did not finish: scan again.";
            }
        } else if(filter == ScoutFilterIlOtp1) {
            why = rules->otp1_unread ?
                      "The app could not read the field after the ATQA: scan again." :
                      "Neither OTP 1's pause nor a SELECT without one came after the ATQA: scan "
                      "again.";
        } else if(filter == ScoutFilterIlMf3 && !scout_rules_sak08(rules)) {
            why = "It shows only with a SAK 08 dump, and yours is not: scan with one.";
        } else if(filter == ScoutFilterIlTp && !scout_rules_sak08(rules)) {
            why = "It shows only with a SAK 08 dump, and yours is not. With TP on, the "
                  "reader may have written to the emulation: check that your tag still "
                  "opens it.";
        } else if(filter == ScoutFilterIlTp && rules->tp.state == ScoutTpHeld) {
            why = "The reader went straight to AUTH, as TP does, but TP's goes to sector 14, "
                  "3.6-4.0 ms after the SAK: it may have no filters.";
        }
        furi_string_printf(app->text, "This reader: unknown. %s\n", why);
    } else if(scout_rules_verdict(rules) == ScoutVerdictOk) {
        furi_string_printf(app->text, "This reader: not seen in %u polls.\n", rules->polls);
    } else {
        furi_string_set_str(app->text, "This reader: not seen, " FILTER_SCOUT_INCOMPLETE ".\n");
    }

    if(filter == ScoutFilterIlTp) filter_scout_scene_detail_tp_auth(app);
    const ScoutWatchResult* pause = &rules->otp1_last;
    if(filter == ScoutFilterIlOtp1 && pause->seen != ScoutWatchNone) {
        furi_string_cat_printf(
            app->text,
            "Last pause alone: %u.%u us wide%s",
            pause->width_x10 / 10U,
            pause->width_x10 % 10U,
            pause->seen == ScoutWatchStray ? ", not OTP 1's 0.5-8 us" : "");
        if(pause->before_us) {
            furi_string_cat_printf(
                app->text, ", %u us before the reader's next frame", pause->before_us);
        }
        furi_string_cat_str(app->text, ".\n");
    }
    if(filter == ScoutFilterVersion) {
        const ScoutDump* dump = scout_engine_get_dump(app->engine);
        if(!dump->has_version) {
            furi_string_cat_str(app->text, "Your dump: no version, so it fails.\n");
        } else {
            furi_string_cat_printf(
                app->text,
                "Your dump: answers %02X, UID starts with %02X, so it %s.\n",
                dump->version_vendor,
                dump->uid0,
                scout_dump_version_ok(dump) ? "passes" : "fails");
        }
    }
    furi_string_cat_printf(app->text, "\n%s", scout_kb_filters[filter].text);
}

static void filter_scout_scene_detail_other(FilterScoutApp* app) {
    const ScoutRules* rules = &app->rules;
    furi_string_reset(app->text);
    if(!scout_rules_others(rules)) {
        furi_string_set_str(
            app->text,
            scout_rules_conclusive(rules) ? "None seen in this scan.\n" :
                                            "None seen, " FILTER_SCOUT_INCOMPLETE ".\n");
    } else {
        for(size_t i = 0; i < rules->other_count; i++) {
            const ScoutOther* other = &rules->other[i];
            const char* name =
                other->short_frame ? NULL : scout_rules_command_name(rules->reader, other->cmd);
            furi_string_cat_printf(
                app->text,
                "%02X%s%s  x%u\n",
                other->cmd,
                other->short_frame ? "(7)" : (name ? " " : ""),
                name ? name : "",
                other->count);
        }
    }
    if(rules->other_dropped) {
        furi_string_cat_printf(app->text, "+%u more\n", rules->other_dropped);
    }
    if(rules->garbled) {
        furi_string_cat_printf(app->text, "Broken frames: %u\n", rules->garbled);
    }
    furi_string_cat_printf(app->text, "\n%s", scout_kb_other_text);
}

static void filter_scout_scene_detail_uid(FilterScoutApp* app, bool with_scan) {
    furi_string_reset(app->text);
    if(with_scan) {
        furi_string_printf(
            app->text,
            "This reader: %u poll%s, nothing asked past the UID.\n%s\n",
            app->rules.polls,
            app->rules.polls == 1U ? "" : "s",
            filter_scout_scan_own_dump(app) ? "" :
                                              "This scan used the app's sample: scan again with "
                                              "your tag's dump.\n");
    }
    furi_string_cat_str(app->text, scout_kb_uid_text);
}

// "\nPasses: Gen1, OTP1": chip names keep it to one line. Nothing when there are none
static void
    filter_scout_scene_detail_names(FuriString* text, const char* label, uint32_t filters) {
    if(!filters) return;
    furi_string_cat_str(text, label);
    const char* separator = "";
    for(size_t i = 0; i < ScoutFilterCount; i++) {
        if(!(filters & SCOUT_FILTER_BIT(i))) continue;
        furi_string_cat_printf(text, "%s%s", separator, scout_kb_filters[i].chip);
        separator = ", ";
    }
}

// A tag's page: its full name, what its "*" means, then the filters of its reader family it
// fails and passes. The "*" and the fails are why it is listed, so they come before the fold
static void filter_scout_scene_detail_blank(FilterScoutApp* app, const ScoutBlank* blank) {
    const char* bracket = blank->alias ? blank->alias : blank->origin;
    furi_string_set_str(app->text, blank->name);
    if(bracket[0]) furi_string_cat_printf(app->text, " (%s)", bracket);
    if(blank->unsure) {
        furi_string_cat_printf(app->text, "*\n* %s", scout_kb_readers[blank->reader].unsure_text);
    }
    const uint32_t filters = scout_rules_reader_filters(blank->reader);
    const uint32_t fails = filters & ~blank->passes;
    if(!fails) {
        furi_string_cat_str(app->text, "\nPasses every filter");
        return;
    }
    // Tags lists a tag only when the scan saw the reader skip every filter it fails, or when the
    // reader stopped at the UID: then no filter is known
    filter_scout_scene_detail_names(app->text, "\nFails: ", fails);
    furi_string_cat_str(
        app->text,
        scout_rules_verdict(&app->rules) == ScoutVerdictStoppedAtUid ? " (not known here)" :
                                                                       " (not run here)");
    filter_scout_scene_detail_names(app->text, "\nPasses: ", filters & blank->passes);
}

#define FILTER_SCOUT_TAG_NFC_FAILED "This tag: unknown, NFC failed. Test again.\n"
#define FILTER_SCOUT_TAG_LEFT       "This tag: unknown, it left mid-test. Test again.\n"

static void filter_scout_scene_detail_too_few(FilterScoutApp* app, const ScoutTagScore* score) {
    furi_string_printf(
        app->text,
        "This tag: unknown, %u of %u runs counted. Hold it still and test again.\n",
        score->n,
        SCOUT_TAG_RUNS);
}

// "an ACK (A)", "a NAK (4)", "a broken frame", "no answer", or the bytes
static void filter_scout_scene_detail_frame(const ScoutTagFrame* frame, char* out, size_t size) {
    if(frame->reply == ScoutTagReplyNone) {
        strlcpy(out, "no answer", size);
    } else if(scout_tag_frame_nibble(frame)) {
        snprintf(
            out, size, "%s (%X)", scout_tag_frame_ack(frame) ? "an ACK" : "a NAK", frame->data[0]);
    } else if(frame->reply == ScoutTagReplyError) {
        strlcpy(out, "a broken frame", size);
    } else {
        scout_tag_frame_format(frame, out, size);
    }
}

static void filter_scout_scene_detail_caught(
    FilterScoutApp* app,
    const ScoutTagScore* score,
    const char* why) {
    furi_string_printf(
        app->text,
        "This tag: caught in %u of %u runs, first: %s.\n",
        score->n - score->k,
        score->n,
        why);
}

static void filter_scout_scene_detail_tag_short(
    FilterScoutApp* app,
    const ScoutTagRun* runs,
    const ScoutTagScore* score) {
    if(score->outcome == ScoutTagUnknown) {
        filter_scout_scene_detail_too_few(app, score);
    } else if(score->k == score->n) {
        furi_string_printf(app->text, "This tag: silent in all %u runs.\n", score->n);
    } else {
        char frame[16];
        filter_scout_scene_detail_frame(&runs[score->first_fail].reply, frame, sizeof(frame));
        furi_string_printf(
            app->text,
            "This tag: answered in %u of %u runs, first with %s.\n",
            score->n - score->k,
            score->n,
            frame);
    }
}

static void
    filter_scout_scene_detail_tag_version(FilterScoutApp* app, const ScoutTagScore* score) {
    const uint8_t uid0 = app->tag.card.uid[0];
    if(score->outcome == ScoutTagUnknown) {
        filter_scout_scene_detail_too_few(app, score);
    } else if(score->k == score->n) {
        const uint8_t vendor =
            app->tag.version[score->first_pass].reply.data[SCOUT_TAG_VERSION_VENDOR];
        furi_string_printf(
            app->text,
            "This tag: vendor %02X, UID starts with %02X: passes in all %u runs.\n",
            vendor,
            uid0,
            score->n);
        // A copy carries the key's UID
        if(!scout_rules_vendor_ok(SCOUT_VENDOR_MIKRON, vendor)) {
            furi_string_cat_str(
                app->text, "A copy with a Vizit key's UID (34...) fails: it must answer 34.\n");
        }
    } else {
        const ScoutTagFrame* reply = &app->tag.version[score->first_fail].reply;
        char why[40];
        if(scout_tag_has_version(reply)) {
            snprintf(
                why,
                sizeof(why),
                "vendor %02X, UID starts with %02X",
                reply->data[SCOUT_TAG_VERSION_VENDOR],
                uid0);
        } else {
            char frame[16];
            filter_scout_scene_detail_frame(reply, frame, sizeof(frame));
            snprintf(why, sizeof(why), "no version, %s", frame);
        }
        filter_scout_scene_detail_caught(app, score, why);
    }
}

// Page 3 before and after, then whether its old value went back: the one thing to act on
static void filter_scout_scene_detail_tag_otp(FilterScoutApp* app) {
    const ScoutTagOtpRun* otp = &app->tag.otp;
    char before[SCOUT_TAG_PAGE_TEXT_MAX];
    char after[SCOUT_TAG_PAGE_TEXT_MAX];
    char write[16];
    scout_tag_page_format(otp->before, before, sizeof(before));
    scout_tag_page_format(otp->after, after, sizeof(after));
    filter_scout_scene_detail_frame(&otp->write, write, sizeof(write));
    switch(scout_tag_otp_verdict(otp)) {
    case ScoutTagOtpNotRead:
        furi_string_set_str(
            app->text,
            otp->hal_fail  ? FILTER_SCOUT_TAG_NFC_FAILED :
            !otp->selected ? FILTER_SCOUT_TAG_LEFT :
                             "This tag: unknown. It sent no page 3: is it an Ultralight?\n");
        break;
    case ScoutTagOtpChanged:
        furi_string_printf(
            app->text,
            "This tag: the write got %s, and page 3 went from %s to %s, so it is caught.\n",
            write,
            before,
            after);
        break;
    case ScoutTagOtpZero:
        furi_string_printf(
            app->text,
            "This tag: unknown. Its page 3 is 00 00 00 00, which the zero write can't change; "
            "the write got %s. Write a key to it and test again.\n",
            write);
        break;
    case ScoutTagOtpNoReadBack:
        furi_string_printf(
            app->text,
            "This tag: unknown. Page 3 was %s, the write got %s, then page 3 couldn't be read "
            "again. Test again.\n",
            before,
            write);
        break;
    case ScoutTagOtpNoAnswer:
        if(otp->hal_fail) {
            furi_string_set_str(app->text, FILTER_SCOUT_TAG_NFC_FAILED);
        } else {
            furi_string_printf(
                app->text,
                "This tag: unknown. Page 3 kept %s, but the write got %s, which doesn't show "
                "the tag acted on it. Test again.\n",
                before,
                write);
        }
        break;
    case ScoutTagOtpKept:
        furi_string_printf(
            app->text,
            "This tag: the write got %s, and page 3 kept %s, so it passes.\n",
            write,
            before);
        break;
    }
    const ScoutTagRestore restore = scout_tag_otp_restore(otp);
    if(restore == ScoutTagRestoreFailed) {
        furi_string_cat_printf(
            app->text, FILTER_SCOUT_UNRESTORED ": it was %s. Write it back.\n", before);
    } else if(restore == ScoutTagRestoreDone) {
        furi_string_cat_printf(app->text, "The app wrote %s back.\n", before);
    }
}

static void filter_scout_scene_detail_tag_otp1(FilterScoutApp* app, const ScoutTagScore* score) {
    const ScoutTagTest* test = &app->tag;
    if(score->outcome == ScoutTagUnknown) {
        filter_scout_scene_detail_too_few(app, score);
    } else if(score->k == score->n) {
        furi_string_printf(
            app->text,
            "This tag: ignored the SELECT after the pause and answered the next poll, in all %u "
            "runs.\n",
            score->n);
    } else {
        const ScoutTagPauseRun* run = &test->otp1[score->first_fail];
        char why[40];
        if(!run->atqa) {
            strlcpy(why, "no ATQA to either REQA", sizeof(why));
        } else if(run->sak.reply == ScoutTagReplyError) {
            strlcpy(why, "a broken frame after the pause", sizeof(why));
        } else if(scout_tag_frame_answered(&run->sak)) {
            char frame[16];
            scout_tag_frame_format(&run->sak, frame, sizeof(frame));
            snprintf(why, sizeof(why), "SAK %s after the pause", frame);
        } else {
            strlcpy(
                why,
                run->recover_atqa ? "no valid SAK to the next poll" : "no ATQA to the next poll",
                sizeof(why));
        }
        filter_scout_scene_detail_caught(app, score, why);
    }

    const ScoutTagScore alone = scout_tag_sees_pause(test);
    if(alone.n) {
        furi_string_cat_printf(
            app->text, "Pause alone: silent in %u of %u runs.\n", alone.k, alone.n);
    }
    if(score->outcome == ScoutTagPass && alone.k < alone.n) {
        furi_string_cat_str(app->text, "It keys on what comes before the pause.\n");
    }
}

static void filter_scout_scene_detail_tag_otp2(FilterScoutApp* app, const ScoutTagScore* score) {
    const ScoutTagTest* test = &app->tag;
    const ScoutTagSweep* nt = &test->nt;
    if(nt->hal_fail || nt->lost) {
        furi_string_set_str(
            app->text, nt->hal_fail ? FILTER_SCOUT_TAG_NFC_FAILED : FILTER_SCOUT_TAG_LEFT);
        return;
    }
    if(!nt->answered) {
        furi_string_set_str(
            app->text, "This tag: unknown. It sent no nT to AUTH: is it a MIFARE Classic?\n");
        return;
    }
    const int32_t slot = scout_tag_slot(nt);
    if(score->outcome == ScoutTagUnknown) {
        furi_string_printf(
            app->text,
            "This tag: unknown. nT in slot %+ld, but only %u of %u runs at +1 found it.\n",
            (long)slot,
            nt->probed,
            SCOUT_TAG_PROBE_RUNS);
    } else if(nt->early) {
        furi_string_printf(
            app->text,
            "This tag: nT in slot %+ld%s, but in run %u at +1 it came sooner, so it is caught.\n",
            (long)slot,
            scout_tag_sweep_open(nt) ? " or later" : "",
            nt->probed);
    } else if(slot >= 1) {
        furi_string_printf(
            app->text,
            "This tag: nT in slot %+ld%s, never sooner than +1 in %u runs, so it passes.\n",
            (long)slot,
            scout_tag_sweep_open(nt) ? " or later" : "",
            nt->probed);
    } else {
        furi_string_printf(
            app->text,
            "This tag: nT in slot %+ld%s, so it is caught.\n",
            (long)slot,
            scout_tag_sweep_floor(nt) ? " or sooner" : "");
    }
    furi_string_cat_printf(app->text, "Last mask step heard: nT %u", nt->last);
    const ScoutTagSweep* sak = &test->sak;
    if(scout_tag_sweep_valid(sak)) {
        const int32_t sak_slot = scout_tag_slot(sak);
        furi_string_cat_printf(
            app->text,
            ", SAK %u.\nIts SAK: slot %+ld, %s.\n",
            sak->last,
            (long)sak_slot,
            sak_slot ? "off ISO's +0" : "as ISO sets it");
    } else {
        furi_string_cat_str(app->text, ".\n");
    }
}

static const char* filter_scout_scene_detail_sign(uint8_t sign) {
    return sign == ScoutTagSignMatch   ? "as the clones" :
           sign == ScoutTagSignDiffers ? "differs" :
                                         "unknown";
}

// Each sign with what MF3 rejects, by the last mask step that heard it
static void filter_scout_scene_detail_tag_mf3(FilterScoutApp* app, const ScoutTagScore* score) {
    const ScoutTagTest* test = &app->tag;
    const ScoutTagMf3 mf3 = scout_tag_mf3(test);
    if(!scout_tag_mf3_testable(test)) {
        furi_string_printf(
            app->text,
            "This tag: unknown. MF3 sends RATS only to SAK 08 tags, and its SAK is %02X.\n",
            test->card.sak);
    } else {
        furi_string_set_str(
            app->text,
            score->outcome == ScoutTagPass ?
                "This tag: one sign differs, so it passes.\n" :
            score->outcome == ScoutTagCaught ?
                "This tag: all three signs match, so it is caught.\n" :
                "This tag: unknown. Hold it still and test again.\n");
    }

    if(mf3.nt == ScoutTagSignUnknown) {
        furi_string_cat_str(app->text, "nT: unknown, see OTP 2.\n");
    } else {
        furi_string_cat_printf(
            app->text,
            "nT: step %u, %s (%u-%u).\n",
            test->nt.last,
            filter_scout_scene_detail_sign(mf3.nt),
            SCOUT_TAG_MF3_NT_FIRST,
            SCOUT_TAG_MF3_NT_LAST);
    }

    const ScoutTagSweep* nak = &test->nak;
    char frame[16];
    filter_scout_scene_detail_frame(&nak->control, frame, sizeof(frame));
    if(mf3.read == ScoutTagSignUnknown) {
        furi_string_cat_str(
            app->text,
            nak->hal_fail ? "READ: unknown, NFC failed.\n" :
            nak->lost     ? "READ: unknown, the tag kept missing or changed its NAK.\n" :
                            "READ: unknown, cut at the first step.\n");
    } else if(!nak->answered) {
        furi_string_cat_printf(app->text, "READ: %s, no NAK, differs.\n", frame);
    } else {
        furi_string_cat_printf(
            app->text,
            "READ: %s at step %u%s, %s (NAK 4, %u-%u).\n",
            frame,
            nak->last,
            scout_tag_sweep_open(nak) ? " or later" : "",
            filter_scout_scene_detail_sign(mf3.read),
            SCOUT_TAG_MF3_NAK_FIRST,
            SCOUT_TAG_MF3_NAK_LAST);
    }

    furi_string_cat_printf(
        app->text,
        "RATS: a NAK in %u of %u runs, %s (any NAK).\n",
        mf3.rats_naks,
        mf3.rats_runs,
        filter_scout_scene_detail_sign(mf3.rats));
    furi_string_cat_str(app->text, "Mask steps run two a slot.\n");
}

static void filter_scout_scene_detail_tag_filter(FilterScoutApp* app, ScoutFilter filter) {
    const ScoutTagScore score = scout_tag_score(&app->tag, filter);
    switch(filter) {
    case ScoutFilterGen1:
        filter_scout_scene_detail_tag_short(app, app->tag.halt_gen1, &score);
        break;
    case ScoutFilterVersion:
        filter_scout_scene_detail_tag_version(app, &score);
        break;
    case ScoutFilterOtp:
        filter_scout_scene_detail_tag_otp(app);
        break;
    case ScoutFilterIlGen1:
        filter_scout_scene_detail_tag_short(app, app->tag.il_gen1, &score);
        break;
    case ScoutFilterIlOtp1:
        filter_scout_scene_detail_tag_otp1(app, &score);
        break;
    case ScoutFilterIlOtp2:
        filter_scout_scene_detail_tag_otp2(app, &score);
        break;
    case ScoutFilterIlMf3:
        filter_scout_scene_detail_tag_mf3(app, &score);
        break;
    default:
        furi_crash("Not a Test tag filter");
    }
    furi_string_cat_printf(app->text, "\n%s", scout_kb_filters[filter].test_text);
}

// The tags that pass and fail what this one did, "*" on those a filter the app can't see may
// stop
static void filter_scout_scene_detail_tag_like(FilterScoutApp* app) {
    uint32_t passed = 0;
    uint32_t caught = 0;
    scout_tag_split(&app->tag, &passed, &caught);
    furi_string_reset(app->text);
    if(!(passed | caught)) {
        furi_string_printf(
            app->text,
            "No filter settled, so any tag would do. Test again.\n\n%s",
            scout_kb_like_text);
        return;
    }
    bool unsure = false;
    for(size_t i = 0; i < scout_kb_blanks_count; i++) {
        const ScoutBlank* blank = &scout_kb_blanks[i];
        if(!scout_kb_blank_behaves(blank, app->tag.reader, passed, caught)) continue;
        furi_string_cat_str(app->text, blank->name);
        if(blank->alias) furi_string_cat_printf(app->text, " (%s)", blank->alias);
        furi_string_cat_str(app->text, blank->unsure ? "*\n" : "\n");
        unsure |= blank->unsure;
    }
    if(furi_string_empty(app->text)) {
        furi_string_set_str(app->text, "None of the tags this app knows.\n");
    }
    if(unsure) {
        furi_string_cat_printf(app->text, "* %s\n", scout_kb_readers[app->tag.reader].unsure_text);
    }
    furi_string_cat_printf(app->text, "\n%s", scout_kb_like_text);
}

void filter_scout_scene_detail_on_enter(void* context) {
    FilterScoutApp* app = context;
    const uint32_t state =
        scene_manager_get_scene_state(app->scene_manager, FilterScoutSceneDetail);
    const uint32_t page = state & ~FILTER_SCOUT_PAGE_WITH_SCAN;
    const bool with_scan = state & FILTER_SCOUT_PAGE_WITH_SCAN;

    const char* title = "About";
    char info[SCOUT_TEXT_INFO_MAX] = "";
    if(state & FILTER_SCOUT_PAGE_TAG) {
        const uint32_t tag_page = state & ~FILTER_SCOUT_PAGE_TAG;
        if(tag_page < ScoutFilterCount) {
            title = scout_kb_filters[tag_page].name;
            strlcpy(info, filter_scout_scene_detail_tag_info(&app->tag, tag_page), sizeof(info));
            filter_scout_scene_detail_tag_filter(app, tag_page);
        } else {
            furi_check(tag_page == FilterScoutPageOther);
            title = "Looks like";
            filter_scout_scene_detail_tag_like(app);
        }
    } else if(state & FILTER_SCOUT_PAGE_BLANK) {
        const size_t index = state & ~FILTER_SCOUT_PAGE_BLANK;
        furi_check(index < scout_kb_blanks_count);
        title = scout_kb_blanks[index].name;
        filter_scout_scene_detail_blank(app, &scout_kb_blanks[index]);
    } else if(page < ScoutFilterCount) {
        title = scout_kb_filters[page].name;
        if(with_scan) {
            filter_scout_scene_detail_scan_info(&app->rules, page, info, sizeof(info));
            filter_scout_scene_detail_filter_scan(app, page);
        } else {
            furi_string_set_str(app->text, scout_kb_filters[page].text);
        }
    } else if(page == FilterScoutPageOther) {
        title = "Other commands";
        filter_scout_scene_detail_other(app);
    } else if(page == FilterScoutPageUid) {
        title = "UID only";
        filter_scout_scene_detail_uid(app, with_scan);
    } else if(page < FilterScoutPageAbout) {
        title = "Which tag?";
        furi_string_set_str(app->text, scout_kb_readers[page - FilterScoutPageTags].tags_text);
    } else {
        furi_check(page == FilterScoutPageAbout);
        furi_string_printf(app->text, "Filter Scout %s\n\n%s", FAP_VERSION, scout_kb_about_text);
    }

    scout_text_set(app->text_view, title, info, furi_string_get_cstr(app->text));
    view_dispatcher_switch_to_view(app->view_dispatcher, FilterScoutViewText);
}

bool filter_scout_scene_detail_on_event(void* context, SceneManagerEvent event) {
    UNUSED(context);
    UNUSED(event);
    return false;
}

void filter_scout_scene_detail_on_exit(void* context) {
    UNUSED(context);
}
