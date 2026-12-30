// SPDX-FileCopyrightText: 2026 LENIX Network Solutions e.U.
// SPDX-License-Identifier: GPL-3.0-only

#include "menu.h"
#include "../nfc/reader.h"
#include "../nfc/lock_read.h"
#include "../storage/load.h"
#include "../storage/backup.h"
#include <dialogs/dialogs.h>
#include <gui/gui.h>
#include <gui/modules/widget.h>
#include <gui/modules/menu.h>
#include <furi/core/event_loop_timer.h>
#include <lenix_nfc_writer_icons.h>
#include <gui/view_dispatcher.h>
#include <stdio.h>
#include <string.h>

typedef enum {
    ReadTag,
    LoadFile,
    LoadBackup,
    Compare,
    Backup,
    WriteData,
    Verify,
    About
} Action;

typedef struct {
    DialogsApp* dialogs;
    ViewDispatcher* dispatcher;
    FuriEventLoopTimer* splash_timer;
    TagReader* reader;
    bool preflight;
    BlockTrial trial;
    bool attempting;
    bool verify_target;
    bool uncertain;
    TagReading tag;
    bool tag_valid;
    TagReading source;
    enum {
        NoSource,
        NfcFile,
        RawBackup
    } reference;
    bool verifying;
    bool previous;
    TagReading prior;
    bool use_prior;
} Writer;

static void message(Writer* app, const char* text) {
    DialogMessage* dialog = dialog_message_alloc();
    dialog_message_set_text(dialog, text, 64, 26, AlignCenter, AlignCenter);
    dialog_message_set_buttons(dialog, NULL, "OK", NULL);
    dialog_message_show(app->dialogs, dialog);
    dialog_message_free(dialog);
}

static void preview(Writer* app, const Payload* payload, const char* origin) {
    DialogMessage* dialog = dialog_message_alloc();
    for(unsigned page = 0; page < 2;) {
        char text[96];
        size_t used = 0;
        for(unsigned row = 0; row < 4; ++row) {
            unsigned block = page * 4 + row;
            const uint8_t* data = &payload->bytes[block * BlockSize];
            char status = lock_mark(payload, block);
            used += snprintf(
                text + used,
                sizeof(text) - used,
                "%u  %02X %02X %02X %02X  %c\n",
                block,
                data[0],
                data[1],
                data[2],
                data[3],
                status);
        }
        dialog_message_set_text(dialog, text, 64, 0, AlignCenter, AlignTop);
        dialog_message_set_buttons(dialog, page ? "Prev" : NULL, origin, page ? NULL : "Next");
        DialogMessageButton button = dialog_message_show(app->dialogs, dialog);
        if(button == DialogMessageButtonRight && !page)
            page = 1;
        else if(button == DialogMessageButtonLeft && page)
            page = 0;
        else
            break;
    }
    dialog_message_free(dialog);
}

static void browse(Writer* app, bool raw) {
    app->reference = NoSource;
    app->source = (TagReading){0};
    DialogsFileBrowserOptions options;
    dialog_file_browser_set_basic_options(&options, raw ? ".bin" : ".nfc", NULL);
    options.base_path = raw ? "/ext" : "/ext/nfc";
    FuriString* path = furi_string_alloc_set_str(raw ? backup_browser_start() : options.base_path);
    if(dialog_file_browser_show(app->dialogs, path, path, &options)) {
        const char* selected = furi_string_get_cstr(path);
        if(raw) {
            if(load_backup(selected, &app->source.payload)) {
                app->reference = RawBackup;
                message(app, "SD backup: 32 bytes\nNo UID or locks\nGeometry unknown");
                preview(app, &app->source.payload, "SD");
            } else {
                message(app, "Cannot read backup\nNeed exactly 32 B");
            }
        } else if(load_dump(selected, &app->source)) {
            app->reference = NfcFile;
            message(app, "SLIX-L / 32 bytes\nFile status only\nL locked   - bit clear\n? unknown");
            preview(app, &app->source.payload, "File");
        } else {
            message(app, "Invalid / incompatible\nNeed SLIX-L, NFC v4\n8 x 4 bytes");
        }
    }
    furi_string_free(path);
}

static void format_uid(char text[17], const uint8_t uid[8]) {
    for(unsigned i = 0; i < 8; ++i) {
        snprintf(text + 2 * i, 3, "%02X", (unsigned)uid[i]);
    }
}

static void show_tag(Writer* app) {
    const TagReading* tag = &app->tag;
    char text[128], uid[17];
    format_uid(uid, tag->uid);
    char protection[32] = "? Lock status unknown";
    if(tag->payload.has_status) {
        snprintf(protection, sizeof(protection), "L locked   - clear");
    } else if(tag->payload.status_error < 0) {
        snprintf(protection, sizeof(protection), "? Invalid lock data");
    } else if(tag->payload.status_error > 0) {
        snprintf(
            protection,
            sizeof(protection),
            "? %s (%d)",
            lock_error_name(tag->payload.status_error),
            tag->payload.status_error);
    }
    snprintf(
        text,
        sizeof(text),
        "Tag: NXP ICODE SLIX-L\nUID %s\n%u blocks x %u B = %u B\n%s",
        uid,
        (unsigned)tag->block_count,
        (unsigned)tag->block_size,
        (unsigned)tag->block_count * tag->block_size,
        protection);
    message(app, text);
    preview(app, &tag->payload, "Tag");
}

static void stop_scan(Writer* app) {
    reader_free(app->reader);
    app->reader = NULL;
    view_dispatcher_switch_to_view(app->dispatcher, 0);
}

static void compare_data(Writer* app);

// Index digits identify the plan and the subset verified by live reads.
static void format_blocks(char text[BlockCount + 1], uint8_t mask) {
    for(unsigned i = 0; i < BlockCount; ++i)
        text[i] = (mask & (1U << i)) ? (char)('0' + i) : '-';
    text[BlockCount] = 0;
}

static void show_write_result(Writer* app) {
    const BlockTrial* trial = &app->trial;
    if(trial->state == TrialVerified) {
        message(app, "Write verified\nAll 32 bytes match\nUID + config OK");
        return;
    }
    if(!app->uncertain) {
        message(app, "Stopped before write");
        return;
    }
    char verified[BlockCount + 1], text[112];
    format_blocks(verified, trial->verified);
    const char* status = trial->state == TrialObservedOld ? "unchanged" :
                         trial->state == TrialUnexpected  ? "mismatch" :
                                                            "unknown";
    snprintf(
        text,
        sizeof(text),
        "Verified: %s\nB%u: %s\nStopped. No retry\nUse Verify Data",
        verified,
        (unsigned)trial->block,
        status);
    message(app, text);
}

static void review_trial(Writer* app, const TrialScan* scan) {
    char uid[17], text[112];
    format_uid(uid, scan->tag.uid);
    for(unsigned i = 0; i < BlockCount; ++i) {
        if(scan->tag.payload.status[i]) {
            message(app, "Locked block\nWrite stopped");
            return;
        }
    }
    app->verify_target = false;
    app->trial = (BlockTrial){0};
    if(app->reference != NfcFile || !valid_reading(&app->source) ||
       !trial_prepare_file(&app->trial, scan, &app->source.payload)) {
        if(app->trial.state == TrialIdentical)
            message(app, "All 32 bytes match\nNo write needed");
        else
            message(app, "Preparation failed\nCheck file and SD");
        return;
    }
    const TrialConsent consent = app->trial.plan;
    char blocks[BlockCount + 1];
    format_blocks(blocks, consent.changed);
    snprintf(
        text,
        sizeof(text),
        "SD: %s\n%s\nBlocks: %s\nMy tag + my file",
        app->trial.backup + sizeof(BACKUP_DIRECTORY),
        uid,
        blocks);
    DialogMessage* dialog = dialog_message_alloc();
    dialog_message_set_text(dialog, text, 64, 24, AlignCenter, AlignCenter);
    dialog_message_set_buttons(dialog, "Cancel", NULL, "Write");
    DialogMessageButton choice = dialog_message_show(app->dialogs, dialog);
    dialog_message_free(dialog);
    if(choice != DialogMessageButtonRight) {
        app->trial.state = TrialStopped;
        return;
    }
    app->verify_target = true;
    app->attempting = true;
    view_dispatcher_switch_to_view(app->dispatcher, 2);
    app->reader = reader_attempt(&app->trial, &consent);
}

static void on_tick(void* context) {
    Writer* app = context;
    if(!app->reader) return;
    ReadResult result = reader_poll(app->reader, &app->tag);
    if(result == ReadWaiting) return;
    TrialScan fresh = {0};
    bool bound = app->verifying && app->verify_target && !app->use_prior &&
                 app->reference == NfcFile;
    bool checked = (app->preflight || bound) && result == ReadComplete &&
                   reader_snapshot(app->reader, &fresh);
    stop_scan(app);
    if(app->attempting) {
        app->attempting = false;
        if(result == ReadTagChanged) {
            message(app, "Target UID changed\nNo write sent");
            return;
        }
        app->uncertain = app->trial.state != TrialStopped && app->trial.state != TrialVerified;
        show_write_result(app);
        return;
    }
    if(bound && result == ReadComplete) {
        if(!checked || !trial_same_target(&app->trial.original, &fresh)) {
            message(app, "UID, config or locks\nchanged or unknown\nVerify stopped");
            return;
        }
    }
    if(app->preflight) {
        app->preflight = false;
        if(checked && app->previous &&
           memcmp(app->prior.uid, fresh.tag.uid, sizeof(app->prior.uid))) {
            message(app, "Target UID changed\nScan Tag first");
            return;
        }
        if(checked)
            review_trial(app, &fresh);
        else
            message(app, "Live check failed\nWrite stopped");
        return;
    }
    switch(result) {
    case ReadComplete:
        app->tag_valid = true;
        if(app->verifying) {
            compare_data(app);
        } else {
            show_tag(app);
        }
        break;
    case ReadTimeout:
        message(app, "No ISO15693 tag\nfound in 15 seconds");
        break;
    case ReadUnsupported:
        message(app, "Other ISO15693 tag\nExpected SLIX-L");
        break;
    case ReadGeometryError:
        message(app, "Memory mismatch\nNeed 8 x 4 bytes");
        break;
    case ReadBlockError:
        message(app, "Block read failed\nHold the tag still");
        break;
    case ReadTagChanged:
        message(app, "Tag changed\nUse one tag only");
        break;
    default:
        message(app, "NFC read failed\nKeep one tag in place");
        break;
    }
}

static void format_locks(char text[BlockCount + 1], const Payload* payload) {
    for(unsigned i = 0; i < BlockCount; ++i)
        text[i] = lock_mark(payload, i);
    text[BlockCount] = 0;
}

static void compare_data(Writer* app) {
    if((!app->use_prior && !app->reference) || !app->tag_valid) {
        message(app, !app->reference ? "Load NFC File or\nLoad Backup first" : "Scan Tag first");
        return;
    }
    const TagReading* source = app->use_prior ? &app->prior : &app->source;
    const bool raw = !app->use_prior && app->reference == RawBackup;
    const char* label = raw ? "SD" : app->use_prior ? "Old" : "File";
    Comparison diff;
    CompareResult result = raw ? compare_payload(&source->payload, &app->tag, &diff) :
                                 compare_readings(source, &app->tag, &diff);
    if(result != CompareOk) {
        message(app, "Incompatible data\nNeed SLIX-L, 8 x 4 B");
        return;
    }

    char file_uid[17], tag_uid[17], file_locks[BlockCount + 1], tag_locks[BlockCount + 1];
    format_uid(file_uid, source->uid);
    format_uid(tag_uid, app->tag.uid);
    format_locks(file_locks, &source->payload);
    format_locks(tag_locks, &app->tag.payload);
    DialogMessage* dialog = dialog_message_alloc();
    unsigned last = 1 + diff.different_count;
    for(unsigned page = 0;;) {
        char text[112];
        if(page == 0) {
            bool changed = app->verifying && app->previous &&
                           memcmp(app->prior.uid, app->tag.uid, sizeof(app->tag.uid));
            bool uid_diff = diff.identity == IdentityDifferent;
            const char* verdict = !app->verifying      ? "8 x 4 B" :
                                  changed              ? "Tag changed" :
                                  diff.different_count ? "Data mismatch" :
                                  raw                  ? "Data match only" :
                                  uid_diff             ? "Data match" :
                                                         "UID + data match";
            snprintf(
                text,
                sizeof(text),
                "%s / %s\nSame %u   Diff %u\nUID: %s\n%s",
                label,
                app->verifying ? "fresh" : "cached",
                BlockCount - diff.different_count,
                diff.different_count,
                raw      ? "unknown" :
                uid_diff ? "different" :
                           "same",
                verdict);
        } else if(page == 1) {
            snprintf(
                text,
                sizeof(text),
                "%s %s\nTag %s\n%s locks %s\nTag locks %s",
                label,
                raw ? "No UID" : file_uid,
                tag_uid,
                label,
                file_locks,
                tag_locks);
        } else {
            unsigned block = diff.different[page - 2];
            const uint8_t* file = source->payload.bytes + block * BlockSize;
            const uint8_t* tag = app->tag.payload.bytes + block * BlockSize;
            snprintf(
                text,
                sizeof(text),
                "Block %u   Diff %u/%u\n%s %02X %02X %02X %02X  %c\nTag %02X %02X %02X %02X  %c",
                block,
                page - 1,
                diff.different_count,
                label,
                file[0],
                file[1],
                file[2],
                file[3],
                file_locks[block],
                tag[0],
                tag[1],
                tag[2],
                tag[3],
                tag_locks[block]);
        }
        dialog_message_set_text(dialog, text, 64, 0, AlignCenter, AlignTop);
        dialog_message_set_buttons(
            dialog, page ? "Prev" : NULL, "OK", page < last ? "Next" : NULL);
        DialogMessageButton button = dialog_message_show(app->dialogs, dialog);
        if(button == DialogMessageButtonRight && page < last)
            ++page;
        else if(button == DialogMessageButtonLeft && page)
            --page;
        else
            break;
    }
    dialog_message_free(dialog);
}

static void backup_tag(Writer* app) {
    char path[BackupPathSize];
    BackupResult result = backup_data(app->tag_valid ? &app->tag : NULL, path);
    switch(result) {
    case BackupOk:
    case BackupWriteError:
    case BackupVerifyError: {
        const char* title = result == BackupOk         ? "SD: 32 B verified" :
                            result == BackupWriteError ? "SD write failed" :
                                                         "SD verify failed";
        char text[100];
        snprintf(
            text,
            sizeof(text),
            "%s\n%s\n%s\n%s",
            title,
            BACKUP_FOLDER,
            path + sizeof(BACKUP_DIRECTORY),
            result == BackupOk ? "SD backup saved" : "Discard this file");
        message(app, text);
        break;
    }
    case BackupMissing:
        message(app, "No tag data\nScan Tag first");
        break;
    case BackupInvalid:
        message(app, "Invalid tag data\nRead the tag again");
        break;
    case BackupNoCard:
        message(app, "SD card not ready\nCheck the card");
        break;
    case BackupNameExhausted:
        message(app, "Name conflict\nPlease retry");
        break;
    default:
        message(app, "Cannot create backup\nCheck SD card");
        break;
    }
}

static void scan(Writer* app, bool verify, bool use_prior) {
    if(app->reader) return;
    app->previous = (verify || app->preflight) && app->tag_valid;
    app->prior = app->previous ? app->tag : (TagReading){0};
    app->use_prior = use_prior;
    app->tag_valid = false;
    app->tag = (TagReading){0};
    app->verifying = verify;
    view_dispatcher_switch_to_view(app->dispatcher, 1);
    bool strict = app->preflight ||
                  (verify && !use_prior && app->reference == NfcFile && app->verify_target);
    app->reader = strict ? reader_preflight() : reader_start();
}

static void verify_data(Writer* app) {
    if(!app->reference && !app->tag_valid) {
        message(app, "Load a file, backup\nor read a tag first");
        return;
    }
    bool use_tag = !app->reference;
    if(app->reference && app->tag_valid) {
        DialogMessage* dialog = dialog_message_alloc();
        dialog_message_set_text(
            dialog, "Verify fresh scan\nagainst", 64, 18, AlignCenter, AlignCenter);
        dialog_message_set_buttons(
            dialog, "Last tag", NULL, app->reference == RawBackup ? "SD" : "File");
        DialogMessageButton choice = dialog_message_show(app->dialogs, dialog);
        dialog_message_free(dialog);
        if(choice != DialogMessageButtonLeft && choice != DialogMessageButtonRight) return;
        use_tag = choice == DialogMessageButtonLeft;
    }
    scan(app, true, use_tag);
}

static void select_item(void* context, uint32_t index) {
    Writer* app = context;
    switch(index) {
    case About:
        message(app, "LENIX NFC Data Writer\n1.0.0\nOwn SLIX-L only\n8 x 4 data bytes");
        break;
    case LoadFile:
        browse(app, false);
        break;
    case LoadBackup:
        browse(app, true);
        break;
    case WriteData:
        if(app->uncertain) {
            message(app, "Unclear result\nVerify Data only\nDo not retry");
            break;
        }
        if(app->reference != NfcFile) {
            message(app, "Load your NFC\nfile first");
            break;
        }
        app->preflight = true;
        scan(app, false, false);
        break;
    case ReadTag:
        scan(app, false, false);
        break;
    case Compare:
        app->verifying = false;
        app->use_prior = false;
        compare_data(app);
        break;
    case Backup:
        backup_tag(app);
        break;
    case Verify:
        verify_data(app);
        break;
    }
}

static bool go_back(void* context) {
    Writer* app = context;
    if(app->reader) {
        if(app->attempting) return true;
        app->preflight = false;
        stop_scan(app);
    } else {
        view_dispatcher_stop(app->dispatcher);
    }
    return true;
}

enum {
    MainMenuView = 0,
    SplashView = 3,
    SplashDurationMs = 1500
};

static void draw_splash(Canvas* canvas, void* model) {
    (void)model;
    canvas_clear(canvas);
    canvas_draw_icon(canvas, 0, 0, &I_lenix_nfc_splash_128x64);
}

static void finish_splash(void* context) {
    Writer* app = context;
    if(!app->splash_timer) return;

    // Input and timeout share the dispatcher's event loop.
    furi_event_loop_timer_free(app->splash_timer);
    app->splash_timer = NULL;
    view_dispatcher_switch_to_view(app->dispatcher, MainMenuView);
}

static bool splash_input(InputEvent* event, void* context) {
    if(event->type == InputTypePress) finish_splash(context);
    return true;
}

int32_t writer_menu(void) {
    Gui* gui = furi_record_open(RECORD_GUI);
    Writer app = {.dialogs = furi_record_open(RECORD_DIALOGS)};
    ViewDispatcher* dispatcher = view_dispatcher_alloc();
    app.dispatcher = dispatcher;
    Widget* prompt = widget_alloc();
    widget_add_string_element(prompt, 64, 10, AlignCenter, AlignCenter, FontPrimary, "Scan Tag");
    widget_add_string_element(
        prompt, 64, 27, AlignCenter, AlignCenter, FontSecondary, "Place your NFC tag");
    widget_add_string_element(
        prompt, 64, 39, AlignCenter, AlignCenter, FontSecondary, "against the Flipper.");
    widget_add_string_element(
        prompt, 64, 56, AlignCenter, AlignCenter, FontSecondary, "Back to cancel");
    Widget* writing = widget_alloc();
    widget_add_string_element(
        writing, 64, 20, AlignCenter, AlignCenter, FontPrimary, "Writing data");
    widget_add_string_element(
        writing, 64, 40, AlignCenter, AlignCenter, FontSecondary, "Keep tag in place");
    view_dispatcher_add_view(dispatcher, 2, widget_get_view(writing));
    Menu* menu = menu_alloc();
    static const struct {
        const char* label;
        const Icon* icon;
    } items[] = {
        [ReadTag] = {"Scan Tag", &I_Scan},
        [LoadFile] = {"Load NFC File", &I_File},
        [LoadBackup] = {"Load Backup", &I_Restore},
        [Compare] = {"Compare Data", &I_Compare},
        [Backup] = {"Save Backup", &I_Save},
        [WriteData] = {"Write Data", &I_Write},
        [Verify] = {"Verify Data", &I_Verify},
        [About] = {"About", &I_Info},
    };
    for(unsigned i = 0; i < COUNT_OF(items); ++i) {
        menu_add_item(menu, items[i].label, items[i].icon, i, select_item, &app);
    }
    View* splash = view_alloc();
    view_set_context(splash, &app);
    view_set_draw_callback(splash, draw_splash);
    view_set_input_callback(splash, splash_input);
    view_dispatcher_add_view(dispatcher, SplashView, splash);
    view_dispatcher_set_event_callback_context(dispatcher, &app);
    view_dispatcher_set_tick_event_callback(dispatcher, on_tick, furi_ms_to_ticks(100));
    view_dispatcher_add_view(dispatcher, 1, widget_get_view(prompt));
    view_dispatcher_set_navigation_event_callback(dispatcher, go_back);
    view_dispatcher_add_view(dispatcher, MainMenuView, menu_get_view(menu));
    view_dispatcher_attach_to_gui(dispatcher, gui, ViewDispatcherTypeFullscreen);
    app.splash_timer = furi_event_loop_timer_alloc(
        view_dispatcher_get_event_loop(dispatcher),
        finish_splash,
        FuriEventLoopTimerTypeOnce,
        &app);
    view_dispatcher_switch_to_view(dispatcher, SplashView);
    furi_event_loop_timer_start(app.splash_timer, furi_ms_to_ticks(SplashDurationMs));
    view_dispatcher_run(dispatcher);
    if(app.splash_timer) furi_event_loop_timer_free(app.splash_timer);
    view_dispatcher_remove_view(dispatcher, SplashView);
    view_free(splash);
    if(app.reader) reader_free(app.reader);
    view_dispatcher_remove_view(dispatcher, 2);
    widget_free(writing);
    view_dispatcher_remove_view(dispatcher, 1);
    widget_free(prompt);
    view_dispatcher_remove_view(dispatcher, MainMenuView);
    menu_free(menu);
    view_dispatcher_free(dispatcher);
    furi_record_close(RECORD_DIALOGS);
    furi_record_close(RECORD_GUI);
    return 0;
}
