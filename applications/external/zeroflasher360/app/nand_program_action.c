/* SPDX-License-Identifier: GPL-2.0-only */
#include "nand_program_action.h"
#include "nand_program.h"
#include "nand_bus.h"
#include "nand_backup.h"
#include "nand_notice.h"
#include "nand_write_record.h"
#include <furi.h>
#include <stdio.h>
#include <string.h>
#include "nand_paths.h"
#define ROOT ZF_DATA_DIR
typedef struct {
    Storage* storage;
    DialogsApp* dialogs;
    NandBus bus;
    File* files[2];
    uint32_t positions[2], sector;
    bool positioned[2];
    NandProgramActionProgress progress;
    void* context;
    NandWriteRecord record;
    uint32_t changed, last_page;
    const char* last_io;
    bool marked, record_failed, cancelled;
} ProgramAction;
static bool progress(ProgramAction* a, const char* title, uint32_t done, uint32_t total) {
    bool ok = !a->progress || a->progress(a->context, title, done, total);
    if(!ok) a->cancelled = true;
    return ok;
}
static bool confirm(ProgramAction* a, const char* title, const char* text, const char* button) {
    if(!progress(a, "Review SD write", 1, 1)) return false;
    DialogMessage* m = dialog_message_alloc();
    dialog_message_set_header(m, title, 64, 0, AlignCenter, AlignTop);
    dialog_message_set_text(m, text, 64, 31, AlignCenter, AlignCenter);
    dialog_message_set_buttons(m, "Cancel", NULL, button);
    bool ok = dialog_message_show(a->dialogs, m) == DialogMessageButtonRight;
    dialog_message_free(m);
    return ok;
}
static bool confirm_write(ProgramAction* a, const NandProgramPlan* plan) {
    const char* name = strrchr(a->record.source, '/') + 1; /* record_valid checked the path */
    size_t length = strlen(name);
    char review[72], range[25];
    if(plan->pages == plan->total_pages)
        snprintf(
            range,
            sizeof range,
            "%lu MiB %s",
            (unsigned long)(plan->pages / 2048),
            plan->emmc ? "system area" : "full NAND");
    else
        snprintf(
            range,
            sizeof range,
            "%08lX..%08lX",
            (unsigned long)a->record.data_offset,
            (unsigned long)(a->record.data_offset + plan->pages * 512u - 1));
    uint32_t units = plan->pages / plan->block_pages;
    uint32_t percent = a->changed * 100u / units;
    snprintf(
        review,
        sizeof review,
        "%s%.20s\n%s\n%lu %s %s%lu%%",
        length > 20 ? "..." : "",
        name + (length > 20 ? length - 17 : 0),
        range,
        (unsigned long)a->changed,
        plan->emmc ? (a->changed == 1 ? "sector" : "sectors") :
                     (a->changed == 1 ? "block" : "blocks"),
        a->changed && !percent ? "<" : "",
        (unsigned long)(a->changed && !percent ? 1 : percent));
    if(!a->changed) return confirm(a, "No changes", review, "Verify");
    return confirm(a, plan->emmc ? "Write eMMC?" : "Write NAND?", review, "Write");
}
static bool file_read(ProgramAction* a, unsigned input, uint32_t off, void* out, size_t n) {
    if(!a->positioned[input] || a->positions[input] != off) {
        if(!storage_file_seek(a->files[input], off, true) ||
           storage_file_get_error(a->files[input]) != FSE_OK) {
            a->positioned[input] = false;
            return false;
        }
    }
    if(storage_file_read(a->files[input], out, n) != n ||
       storage_file_get_error(a->files[input]) != FSE_OK) {
        a->positioned[input] = false;
        return false;
    }
    a->positions[input] = off + (uint32_t)n;
    a->positioned[input] = true;
    return true;
}
static bool program_read(void* ctx, NandProgramInput input, uint32_t off, void* out, size_t n) {
    ProgramAction* a = ctx;
    a->last_page = off / a->sector;
    a->last_io = input == NandProgramTarget ? "Xbox read" :
                 input == NandProgramBackup ? "Backup read" :
                                              "Source read";
    if(input == NandProgramTarget) {
        uint8_t raw[528];
        if(off % a->sector || n != a->sector || !nand_bus_read_page(&a->bus, off / a->sector, raw))
            return false;
        memcpy(out, raw, n);
        return true;
    }
    return file_read(a, (unsigned)input, off, out, n);
}
static bool mark_write(ProgramAction* a) {
    if(!a->changed) return false; /* Verify-only consent can never create a pending write. */
    if(a->marked) return true;
    if(a->record_failed) return false;
    a->marked = nand_write_begin(a->storage, &a->record);
    a->record_failed = !a->marked;
    return a->marked;
}
static bool program_erase(void* ctx, uint32_t page) {
    ProgramAction* a = ctx;
    a->last_io = "Erase";
    a->last_page = page;
    return mark_write(a) && nand_bus_erase_block(&a->bus, page);
}
static bool program_write(void* ctx, uint32_t page, const uint8_t raw[528]) {
    ProgramAction* a = ctx;
    a->last_io = "Write";
    a->last_page = page;
    return mark_write(a) && nand_bus_write_page(&a->bus, page, raw);
}
static bool program_progress(void* ctx, NandProgramStage stage, uint32_t done, uint32_t total) {
    static const char* titles[] = {
        "Validate source",
        "Recheck backup",
        "Program console image",
        "Verify entire target",
        "Verify recovery backup",
        "Compare blocks"};
    return progress(ctx, titles[stage], done, total);
}
static bool backup_progress(void* ctx, const char* title, uint32_t done, uint32_t total) {
    return progress(ctx, title, done, total);
}
typedef struct {
    NandProgramActionProgress callback;
    void* context;
} Review;
static bool review_progress(void* ctx, uint32_t done, uint32_t total) {
    Review* r = ctx;
    return !r->callback ||
           r->callback(r->context, "Verify recovery backup", total ? done : 1, total ? total : 1);
}
/* Release the encoding scratch space before entering the write/verify path. */
static __attribute__((noinline)) bool record_valid(const NandWriteRecord* record) {
    uint8_t encoded[NAND_WRITE_RECORD_BYTES];
    return nand_write_encode(record, encoded);
}
bool nand_program_action_previewed(
    Storage* storage,
    DialogsApp* dialogs,
    const char* selected,
    uint32_t off,
    bool full_image,
    NandProgramActionProgress callback,
    void* context,
    NandSourceGuard guard,
    bool (*prepare_link)(void*),
    NandPreviewReview preview) {
    ProgramAction action = {
        .storage = storage, .dialogs = dialogs, .progress = callback, .context = context};
    ProgramAction* a = &action;
    if(nand_write_load(storage, &a->record) != NandWriteMissing) {
        Review review = {callback, context};
        nand_write_review_action(storage, dialogs, review_progress, &review);
        return false; /* Even an acknowledged record never resumes this request. */
    }
    if(!selected || !guard || !prepare_link) {
        nand_notice(dialogs, "Write blocked", "No source approval.");
        return false;
    }
    a->files[0] = storage_file_alloc(storage);
    a->files[1] = storage_file_alloc(storage);
    FuriString* source = furi_string_alloc_set_str(selected ? selected : "");
    FuriString* saved = furi_string_alloc();
    NandProgramResult result = NandProgramInvalid;
    const char* error = NULL;
    bool succeeded = false, backup_ready = false;
    if(!a->files[0] || !a->files[1]) {
        error = "Not enough memory for console files. No write performed.";
        goto done;
    }
    if(furi_string_end_withi(source, ".part") ||
       !storage_file_open(
           a->files[0], furi_string_get_cstr(source), FSAM_READ, FSOM_OPEN_EXISTING) ||
       storage_file_get_error(a->files[0]) != FSE_OK) {
        error = "Select a finalized physical image. Unfinished .part files are refused.";
        goto done;
    }
    uint64_t bytes = storage_file_size(a->files[0]);
    if(storage_file_get_error(a->files[0]) != FSE_OK) {
        error = "Cannot read image size.";
        goto done;
    }
    if(!confirm(
           a,
           "Experimental",
           "Same console only\nStandby, leads set\nCheck file & back up",
           "Check"))
        goto done;
    if(!prepare_link(context)) goto done;
    uint32_t config;
    if(!nand_bus_open(&a->bus, &config)) {
        error = "No console link.\nCheck wiring and\nstandby power.";
        goto done;
    }
    NandProgramPlan plan;
    if(!nand_program_plan(config, bytes, off, &plan)) {
        error =
            "Invalid range. NAND requires full erase blocks (data + spare); eMMC requires 512-byte sectors within the first 48 MiB. No write performed.";
        goto done;
    }
    if(full_image && (off || plan.pages != plan.total_pages)) {
        error = "Full image must match console capacity. No write performed.";
        goto done;
    }
    a->sector = plan.sector;
    NandProgramIo io = {a, program_read, program_erase, program_write, program_progress};
    uint8_t before[32];
    result = nand_program_check_source(&io, config, bytes, off, before);
    if(result != NandProgramOk) {
        error = nand_program_error(result);
        goto done;
    }
    error = guard(context, &io, config, bytes, before);
    if(error) goto done;
    NandBackupEvidence backup;
    backup_ready = nand_backup_create_evidence(
        storage,
        &a->bus,
        plan.total_pages,
        plan.sector,
        "prewrite_backup",
        saved,
        backup_progress,
        a,
        &backup);
    if(!backup_ready ||
       !storage_file_open(
           a->files[1], furi_string_get_cstr(saved), FSAM_READ, FSOM_OPEN_EXISTING) ||
       storage_file_get_error(a->files[1]) != FSE_OK) {
        error = a->cancelled ? "Backup cancelled." :
                               "SD backup stopped.\nCheck card space,\nwiring and standby.";
        goto done;
    }
    if(storage_file_size(a->files[0]) != bytes || storage_file_get_error(a->files[0]) != FSE_OK ||
       storage_file_size(a->files[1]) != backup.bytes ||
       storage_file_get_error(a->files[1]) != FSE_OK) {
        error = "Check source and backup sizes. No write performed.";
        goto done;
    }
    if(strlen(furi_string_get_cstr(source)) >= sizeof a->record.source ||
       strlen(furi_string_get_cstr(saved)) >= sizeof a->record.backup) {
        error = "Source/backup path too long for recovery record. No write performed.";
        goto done;
    }
    a->record.config = config;
    a->record.source_bytes = (uint32_t)bytes;
    a->record.data_offset = off;
    memcpy(a->record.source_sha256, before, 32);
    a->record.backup_bound = true;
    memcpy(a->record.backup_sha256, backup.sha256, 32);
    strcpy(a->record.source, furi_string_get_cstr(source));
    strcpy(a->record.backup, furi_string_get_cstr(saved));
    if(!record_valid(&a->record)) {
        error = "Invalid recovery record. No write performed.";
        goto done;
    }
    if(plan.pages != plan.total_pages || memcmp(before, backup.sha256, 32))
        result = nand_program_preview(&io, config, bytes, off, &a->changed);
    if(result != NandProgramOk) {
        error = nand_program_error(result);
        goto done;
    }
    if(!progress(a, "Backup verified", 1, 1)) goto done;
    if(preview && !preview(context, &plan, a->changed)) {
        error = "Preview cancelled.";
        goto done;
    }
    if(!confirm_write(a, &plan)) goto done;
    result = nand_program_range_bound(&io, config, bytes, off, before, backup.sha256);
    if(result == NandProgramOk &&
       (storage_file_size(a->files[0]) != bytes || storage_file_get_error(a->files[0]) != FSE_OK))
        result = NandProgramSourceChanged;
    if(result == NandProgramOk && (storage_file_size(a->files[1]) != backup.bytes ||
                                   storage_file_get_error(a->files[1]) != FSE_OK))
        result = NandProgramBackupChanged;
    succeeded = result == NandProgramOk;
    error = nand_program_error(result);
done:
    if(a->bus.active) nand_bus_close(&a->bus);
    bool closed = true;
    for(unsigned i = 0; i < 2; ++i) {
        if(!a->files[i]) continue;
        if(storage_file_is_open(a->files[i]) &&
           (!storage_file_close(a->files[i]) || storage_file_get_error(a->files[i]) != FSE_OK))
            closed = false;
        storage_file_free(a->files[i]);
    }
    if(succeeded && !closed) {
        succeeded = false;
        error = "SD close failed.";
    }
    if(a->record_failed) error = "SD record failed.\nKeep write.pending.";
    if(succeeded && a->marked && !nand_write_archive(storage, &a->record, true)) {
        succeeded = false;
        error = "Readback passed.\nArchive failed.";
    }
    (void)progress(a, "SD operation done", 1, 1);
    FuriString* report = furi_string_alloc();
    if(succeeded) {
        furi_string_printf(
            report,
            "%s\n%s\nBackup checked\n%s",
            a->marked ? "Readback passed." : "Already identical.",
            plan.emmc ? "48 MiB area checked" : "Full NAND checked",
            strrchr(a->record.source, '/') + 1);
    } else {
        if(a->marked)
            furi_string_cat_str(
                report, "Leave console off.\nSettings\n> Recovery\n> Check SD write\n");
        if(!a->record_failed && a->last_io && error &&
           (result == NandProgramIoError || result == NandProgramMismatch))
            furi_string_cat_printf(
                report,
                "%s\n%s %lu",
                result == NandProgramMismatch ? "Console mismatch" : a->last_io,
                a->sector == 512 ? "Sector" : "Page",
                (unsigned long)a->last_page);
        else
            furi_string_cat_str(report, error ? error : "Cancelled.");
    }
    if(!furi_string_empty(saved))
        furi_string_cat_printf(
            report,
            "\n%s\n%s",
            backup_ready ? "Keep SD backup:" : "Attempted path:",
            furi_string_get_cstr(saved));
    nand_notice(
        a->dialogs,
        succeeded ? (a->marked ? "Write verified" : "Image verified") :
        a->marked ? "Write uncertain" :
                    "No write started",
        furi_string_get_cstr(report));
    furi_string_free(report);
    furi_string_free(source);
    furi_string_free(saved);
    return succeeded;
}

bool nand_program_action_verified(
    Storage* storage,
    DialogsApp* dialogs,
    const char* selected,
    uint32_t off,
    bool full_image,
    NandProgramActionProgress callback,
    void* context,
    NandSourceGuard guard,
    bool (*prepare_link)(void*)) {
    return nand_program_action_previewed(
        storage, dialogs, selected, off, full_image, callback, context, guard, prepare_link, NULL);
}

void nand_program_action(
    Storage* storage,
    DialogsApp* dialogs,
    const char* selected,
    uint32_t off,
    bool full_image,
    NandProgramActionProgress callback,
    void* context,
    NandSourceGuard guard,
    bool (*prepare_link)(void*)) {
    (void)nand_program_action_verified(
        storage, dialogs, selected, off, full_image, callback, context, guard, prepare_link);
}
