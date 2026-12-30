/* SPDX-License-Identifier: GPL-2.0-only */
#include <furi.h>
#include <gui/gui.h>
#include <notification/notification_messages.h>
#include <furi_hal_rtc.h>
#include "zf_bench.h"
#include "zf_state.h"
#include "zf_audit.h"
#include "../app/nand_publish.h"
#include <gui/modules/submenu.h>
#include <gui/modules/text_input.h>
#include <gui/view_dispatcher.h>
#include <stdio.h>
#include <stdlib.h>
#include "zf_checks.h"
#include "zf_import.h"
#include <core/memmgr_heap.h>
#include "../app/nand_session.h"
#include <string.h>

#include "../app/nand_backup.h"
#include "../app/nand_notice.h"
#include "../app/nand_program.h"
#include "../app/nand_program_action.h"
#include "../app/nand_write_record.h"
#include "zf_host.h"
#include "zf_compare.h"
#include "zf_menu.h"
#include "zf_workflow.h"

#define ZF_EMMC_SECTORS 98304u

/* Keep UI tasks and their stack frames out of the entry point. Momentum
 * allocates each ELF section separately. The entry stays in .text. */
#define ZF_UI_CODE __attribute__((section(".zf_ui"), noinline))

/* A qualification belongs to its wiring, never to the last SD file viewed. */
typedef struct {
    const char* board;
    uint32_t config;
    uint16_t khz;
    bool emmc, fallback;
} LinkStatus;

typedef struct {
    Storage* storage;
    DialogsApp* dialogs;
    Gui* gui;
    ViewPort* viewport;
    FuriMessageQueue* keys;
    FuriMutex* mutex;
    ZfPreferences prefs;
    struct {
        ZfMeter meter;
        ZfImageTiming timing;
        const char* result;
        char step[28];
    } last;
    ZfMenuState menu;
    ZfMenuAction action;
    ZfFile* file;
    bool viewing, partial, picking_second, quiet;
    char recognized[ZfFolderSize];
    bool wiring, gpio_map;
    unsigned board, wire;
    ZfMap* map;
    const char* stage;
    const char* hint;
    char transport[24], detected[28];
    LinkStatus links[ZfTransportSpi1 + 1];
    uint32_t retry_ceiling, retry_config;
    char backup_name[ZfStemMax + sizeof(".nand")];
    ZfMeter meter, completed;
    ZfForecast forecast;
    char completed_step[28];
    ZfImageTiming sd_timing;
    unsigned sector;
    uint32_t percent;
    bool running;
    bool show_progress;
    bool cancelled;
} ZfApp;

static ZfFile preview; /* One foreground viewer or library preview. */

const char* zf_uart_run(FuriMessageQueue* keys, bool dual);
bool zf_emmc_card_info(NandBus* bus, uint8_t registers[544]);

/* Caller holds the UI mutex. */
static void zf_transport_label(ZfApp* zf) {
    ZfTransportProfile profile = zf_transport_profile();
    const char* pins = profile == ZfTransportSpi1 ? "SPI1" : "GPIO";
    LinkStatus* link = &zf->links[profile];
    if(profile == ZfTransportSafe || !zf_transport_ready()) *link = (LinkStatus){0};
    if(!link->khz) {
        snprintf(
            zf->transport,
            sizeof(zf->transport),
            "%s",
            profile == ZfTransportSafe ? "Wiring: not selected" :
            profile == ZfTransportSpi1 ? "SPI1  Not tested" :
                                         "GPIO  Not tested");
        strcpy(zf->detected, "Console not checked");
        return;
    }
    snprintf(
        zf->transport,
        sizeof(zf->transport),
        "%s %lu kHz%s",
        pins,
        (unsigned long)link->khz,
        link->fallback ? " (safe)" : "");
    snprintf(
        zf->detected,
        sizeof(zf->detected),
        "Last: %s%s%s",
        link->board ? link->board : "",
        link->board ? " " : "",
        link->emmc ? "eMMC" : "NAND");
}

ZF_UI_CODE static void zf_draw_map(Canvas* canvas, const ZfMap* map) {
    canvas_set_font(canvas, FontSecondary);
    unsigned first = map->selected & ~63u;
    char line[32];
    snprintf(
        line,
        sizeof(line),
        "%s %u / %u",
        map->logical ? "Group" : "Block",
        map->selected,
        map->blocks - 1);
    canvas_draw_str(canvas, 2, 8, line);
    for(unsigned i = 0; i < 64 && first + i < map->blocks; ++i) {
        unsigned x = 8 * (i % 16), y = 10 + 10 * (i / 16);
        unsigned flags = map->flags[first + i];
        const char* mark = flags & ZfBad     ? "B" :
                           flags & ZfEcc     ? "E" :
                           flags & ZfRemap   ? "R" :
                           flags & ZfChanged ? "+" :
                                               ".";
        if(first + i == map->selected) {
            canvas_draw_box(canvas, x, y, 8, 10);
            canvas_set_color(canvas, ColorWhite);
        }
        canvas_draw_str(canvas, x + 1, y + 8, mark);
        canvas_set_color(canvas, ColorBlack);
    }
    canvas_draw_str(canvas, 2, 62, "Up/Dn jump   OK details");
}

/* Pin numbers are relative to the board's pin-1 mark. Guide controls
 * never switch the selected transport or configure any GPIO. */
ZF_UI_CODE static void zf_draw_wiring(Canvas* canvas, const ZfApp* zf) {
    static const char* const boards[] = {"Trinity", "Corona", "Phat"};
    static const char* const signals[] = {"MOSI", "SS", "CLK", "MISO", "GND", "RST", "DBG"};
    static const uint8_t pins[][7] = {{2, 7, 5, 3, 8, 6, 4}, {16, 6, 7, 15, 8, 5, 4}};
    static const uint8_t pad[] = {1, 2, 3, 4, 6, 5, 6};
    char line[36];
    canvas_set_font(canvas, FontSecondary);
    snprintf(
        line,
        sizeof(line),
        "%s   < %s >   %u/7",
        boards[zf->board],
        zf->gpio_map ? "GPIO" : "SPI1",
        zf->wire + 1);
    canvas_draw_str(canvas, 2, 9, line);
    canvas_draw_line(canvas, 0, 11, 127, 11);
    for(unsigned row = 0; row < 4; ++row) {
        unsigned i = row + (zf->wire > 3 ? zf->wire - 3 : 0);
        const char* header = zf->board == 2 ? (i < 5 ? "9-pin" : "J2B1") :
                                              (i < 5 ? "J2C1" : "J2C3");
        unsigned y = 20 + 10 * row;
        if(i == zf->wire) {
            canvas_draw_box(canvas, 0, y - 8, 128, 10);
            canvas_set_color(canvas, ColorWhite);
        }
        snprintf(line, sizeof(line), "F%u", pins[zf->gpio_map][i]);
        canvas_draw_str(canvas, 3, y, line);
        canvas_draw_line(canvas, 22, y - 3, 31, y - 3);
        canvas_draw_str(canvas, 35, y, signals[i]);
        canvas_draw_line(canvas, 63, y - 3, 72, y - 3);
        snprintf(line, sizeof(line), "%s.%u", header, pad[i]);
        canvas_draw_str(canvas, 77, y, line);
        canvas_set_color(canvas, ColorBlack);
    }
    canvas_draw_str(canvas, 2, 62, "Up/Down   OK board");
}

ZF_UI_CODE static void zf_draw(Canvas* canvas, void* context) {
    ZfApp* zf = context;
    furi_mutex_acquire(zf->mutex, FuriWaitForever);
    canvas_clear(canvas);
    if(zf->running && zf->action == ZfActionAbout) {
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str_aligned(canvas, 64, 11, AlignCenter, AlignBottom, "ZeroFlasher360");
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str_aligned(
            canvas, 64, 23, AlignCenter, AlignBottom, "Xbox 360 flash programmer");
        canvas_draw_str_aligned(canvas, 64, 34, AlignCenter, AlignBottom, "v0.1");
        canvas_draw_str_aligned(
            canvas, 64, 49, AlignCenter, AlignBottom, "github.com/RaggedBlade/");
        canvas_draw_str_aligned(canvas, 64, 60, AlignCenter, AlignBottom, "ZeroFlasher360");
        furi_mutex_release(zf->mutex);
        return;
    }
    if(zf->wiring) {
        zf_draw_wiring(canvas, zf);
        furi_mutex_release(zf->mutex);
        return;
    }
    if(zf->map) {
        zf_draw_map(canvas, zf->map);
        furi_mutex_release(zf->mutex);
        return;
    }
    const ZfMenuPage* page = zf_menu_page(&zf->menu);
    const ZfMenuItem* item = zf_menu_current(&zf->menu);
    const ZfFile* file = zf->viewing ? zf->file : NULL;
    bool prepare = zf->action == ZfActionSdWrite;
    bool exporting = zf->action == ZfActionSdExport || zf->action == ZfActionUsbBench;
    const char* title = page->title;
    if(file)
        title = (prepare || exporting) ? item->label : "Image info";
    else if(zf->running)
        title = zf->action == ZfActionOpen   ? "SD image" :
                zf->action == ZfActionReview ? "Check SD write" :
                                               item->label;
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 2, 9, title);
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_line(canvas, 0, 11, 127, 11);
    char position[12] = {0}, progress_hint[36];
    const char* hint = item->hint;
    if(file) {
        unsigned end = MIN(file->count, file->first + ZfVisibleRows);
        snprintf(position, sizeof(position), "%u/%u", end, file->count);
        for(unsigned i = file->first; i < end; ++i) {
            char row[sizeof(file->lines[0])];
            memcpy(row, file->lines[i], sizeof(row));
            size_t n = strlen(row);
            while(n && canvas_string_width(canvas, row) > 124)
                row[--n] = 0;
            canvas_draw_str(canvas, 2, 19 + (i - file->first) * 10, row);
        }
        if(exporting)
            hint = zf_file_usb_config(file) ? "OK share read-only" : "OK why unavailable";
        else if(prepare)
            hint = zf_file_block_reason(file) ? "OK why unavailable" : "OK check and back up";
        else
            hint = "Scroll     OK actions";
    } else if(zf->running) {
        if(zf->show_progress) {
            const ZfMeter* m = &zf->meter;
            char line[40];
            canvas_draw_str(canvas, 2, 20, zf->stage);
            if(m->total) {
                canvas_draw_frame(canvas, 2, 24, 94, 7);
                canvas_draw_box(canvas, 3, 25, zf->percent * 92 / 100, 5);
                snprintf(line, sizeof(line), "%lu%%", (unsigned long)zf->percent);
                canvas_draw_str_aligned(canvas, 126, 31, AlignRight, AlignBottom, line);
            } else {
                snprintf(line, sizeof(line), "%lu pages", (unsigned long)m->last);
                canvas_draw_str(canvas, 2, 30, line);
            }
            if(m->rate && m->kib)
                snprintf(line, sizeof(line), "%lu KiB/s", (unsigned long)m->kib);
            else
                strcpy(line, m->rate ? "<1 KiB/s" : "Measuring...");
            canvas_draw_str(canvas, 2, 40, line);
            snprintf(
                line,
                sizeof(line),
                "Time %lu:%02lu",
                (unsigned long)m->elapsed / 60,
                (unsigned long)m->elapsed % 60);
            canvas_draw_str_aligned(canvas, 126, 40, AlignRight, AlignBottom, line);
            if(exporting && zf->sd_timing.batch && zf->prefs.details)
                snprintf(
                    line,
                    sizeof(line),
                    "SD wait %u%%   Batch %u",
                    zf->sd_timing.wait_percent,
                    zf->sd_timing.batch);
            else if(m->total && m->last == m->total)
                strcpy(line, exporting ? "Sent. Check PC copy" : "Step complete");
            else if(m->eta)
                snprintf(
                    line,
                    sizeof(line),
                    m->projected ? "Est. left %lu:%02lu" : "Step left %lu:%02lu",
                    (unsigned long)m->remaining / 60,
                    (unsigned long)m->remaining % 60);
            else
                strcpy(line, m->total ? "Estimating time" : "PC sets length");
            canvas_draw_str(canvas, 2, 50, line);
        } else if(zf->hint) {
            canvas_draw_str(canvas, 3, 22, zf->stage);
            canvas_draw_str(canvas, 3, 35, zf->hint);
            if(exporting || zf->action == ZfActionCapture)
                canvas_draw_str(canvas, 3, 48, zf->backup_name);
            else if(zf->menu.page != ZfMenuUart)
                canvas_draw_str(canvas, 3, 48, zf->transport);
        } else
            canvas_draw_str(canvas, 3, 26, zf->stage);
        hint = zf->hint ? "Back ends session" :
               zf->show_progress && zf->action == ZfActionBackup &&
                       strstr(zf->transport, "(safe)") ?
                          zf->transport :
                          "Back to cancel";
        if(zf->prefs.details && zf->show_progress && zf->meter.total &&
           zf->meter.last < zf->meter.total && zf->meter.total < (16u << 20)) {
            snprintf(
                progress_hint,
                sizeof(progress_hint),
                "%lu/%lu  Back %s",
                (unsigned long)zf->meter.last,
                (unsigned long)zf->meter.total,
                zf->hint ? "ends" : "stops");
            if(canvas_string_width(canvas, progress_hint) <= 124) hint = progress_hint;
        }
    } else {
        snprintf(
            position, sizeof(position), "%u/%u", zf->menu.selected + 1, (unsigned)page->count);
        unsigned first = zf_menu_first_visible(&zf->menu);
        for(unsigned row = 0; row < ZfMenuRows && row + first < page->count; ++row) {
            unsigned index = row + first;
            unsigned y = 19 + row * 10;
            if(index == zf->menu.selected) {
                canvas_draw_box(canvas, 0, y - 7, 128, 10);
                canvas_set_color(canvas, ColorWhite);
            }
            canvas_draw_str(canvas, 3, y, page->items[index].label);
            if(page->items[index].action == ZfActionNone) canvas_draw_str(canvas, 120, y, ">");
            canvas_set_color(canvas, ColorBlack);
        }
        if(zf->partial && ((zf->menu.page == ZfMenuHome && item->submenu == ZfMenuRead) ||
                           item->action == ZfActionBackup))
            hint = "Unfinished read on SD";
        if(zf->menu.page == ZfMenuConnection && item->action == ZfActionRetest)
            hint = zf->transport;
        else if(zf->menu.page == ZfMenuInfo && item->action == ZfActionDetect)
            hint = zf->detected;
    }
    if(*position) canvas_draw_str_aligned(canvas, 126, 10, AlignRight, AlignBottom, position);
    canvas_draw_line(canvas, 0, 52, 127, 52);
    canvas_draw_str(canvas, 2, 62, hint);
    furi_mutex_release(zf->mutex);
}

static void zf_input(InputEvent* event, void* context) {
    ZfApp* zf = context;
    if(event->type == InputTypeShort || (event->type == InputTypeRepeat &&
                                         (event->key == InputKeyUp || event->key == InputKeyDown)))
        furi_message_queue_put(zf->keys, &event->key, 0);
}

static void zf_notify(ZfApp* zf) {
    if(!zf->prefs.vibrate) return;
    NotificationApp* app = furi_record_open(RECORD_NOTIFICATION);
    notification_message(app, &sequence_single_vibro);
    furi_record_close(RECORD_NOTIFICATION);
}

/* USB reports on the application thread, after completing its data transfer.
 * Only local operations poll keys here. USB owns its cancellation queue. */
ZF_UI_CODE static void
    zf_transfer(void* context, const char* stage, uint32_t done, uint32_t total, unsigned unit) {
    ZfApp* zf = context;
    furi_mutex_acquire(zf->mutex, FuriWaitForever);
    bool show = unit && (total > 1 || !total);
    bool reset = zf->stage != stage || show != zf->show_progress;
    if(reset || done < zf->meter.last)
        zf_forecast_stage(&zf->forecast, zf->stage, &zf->meter, stage);
    bool changed = zf_meter_update(
        &zf->meter, reset, furi_get_tick(), furi_ms_to_ticks(1000), done, total, unit);
    if(changed) zf_forecast_apply(&zf->forecast, stage, &zf->meter);
    zf->stage = stage;
    zf->show_progress = show;
    if(show && total && done == total && (!reset || !zf->completed.total)) {
        zf->completed = zf->meter;
        snprintf(zf->completed_step, sizeof(zf->completed_step), "%.27s", stage);
    }
    if(zf->action == ZfActionSdExport || zf->action == ZfActionUsbBench)
        zf->sd_timing = total && done == total ? zf_usb_image_timing() : (ZfImageTiming){0};
    if(changed) zf->percent = total ? (uint32_t)((uint64_t)MIN(done, total) * 100 / total) : 0;
    furi_mutex_release(zf->mutex);
    if(changed) view_port_update(zf->viewport);
    if(zf->hint && show && total && done == total && !strcmp(stage, "USB read")) zf_notify(zf);
}

static bool zf_progress(void* context, const char* stage, uint32_t done, uint32_t total) {
    ZfApp* zf = context;
    InputKey key;
    while(furi_message_queue_get(zf->keys, &key, 0) == FuriStatusOk) {
        if(key == InputKeyBack) zf->cancelled = true;
    }
    /* Local page counts fit in 1 Mi pages. Publication and recovery hash
     * passes count bytes (minimum supported full image is 16 MiB). */
    unsigned unit = total >= (16u << 20) ? 1 : zf->sector;
    zf_transfer(zf, stage, done, total, total > 1 ? unit : 0);
    return !zf->cancelled;
}

static DialogMessageButton zf_choice(
    ZfApp* zf,
    const char* title,
    const char* text,
    const char* left,
    const char* center,
    const char* right) {
    DialogMessage* dialog = dialog_message_alloc();
    dialog_message_set_header(dialog, title, 64, 0, AlignCenter, AlignTop);
    dialog_message_set_text(dialog, text, 64, 31, AlignCenter, AlignCenter);
    dialog_message_set_buttons(dialog, left, center, right);
    DialogMessageButton choice = dialog_message_show(zf->dialogs, dialog);
    dialog_message_free(dialog);
    return choice;
}

static bool zf_group(const char* path, char dir[NAND_SESSION_PATH]);

/* A history entry describes one successful operation. Neither the log nor
 * settings may authorize a write or identify a live console. */
ZF_UI_CODE static void zf_finished(ZfApp* zf, const char* result, const char* path) {
    zf->last.result = result;
    zf->last.meter = zf->completed;
    strcpy(zf->last.step, zf->completed_step);
    if(!zf->completed.total && zf->show_progress && zf->meter.rate) {
        zf->last.meter = zf->meter;
        snprintf(zf->last.step, sizeof(zf->last.step), "%.27s", zf->stage);
    }
    zf->last.timing = zf->sd_timing;
    if(!zf->hint) zf_notify(zf);
    char dir[NAND_SESSION_PATH];
    if(path && zf_group(path, dir)) {
        DateTime now;
        furi_hal_rtc_get_datetime(&now);
        ZfHistory history;
        char row[24];
        snprintf(
            row,
            sizeof(row),
            "%02u/%02u %02u:%02u %.8s",
            now.month % 100u,
            now.day % 100u,
            now.hour % 100u,
            now.minute % 100u,
            result);
        zf_history(zf->storage, dir, &history, row);
    }
}

ZF_UI_CODE static void zf_last(ZfApp* zf) {
    if(!zf->last.result) {
        nand_notice(zf->dialogs, "Last transfer", "No completed job\nin this session.");
        return;
    }
    const ZfMeter* m = &zf->last.meter;
    char text[96];
    if(m->rate)
        snprintf(
            text,
            sizeof(text),
            "%.20s\n%lu KiB/s\nTime %lu:%02lu",
            zf->last.step,
            (unsigned long)m->kib,
            (unsigned long)m->elapsed / 60,
            (unsigned long)m->elapsed % 60);
    else
        strcpy(text, "No timed step");
    if(zf->last.timing.batch && m->rate)
        snprintf(
            text,
            sizeof(text),
            "%lu KiB/s   %lu:%02lu\nSD wait %u%%\nBatch %u pages",
            (unsigned long)m->kib,
            (unsigned long)m->elapsed / 60,
            (unsigned long)m->elapsed % 60,
            zf->last.timing.wait_percent,
            zf->last.timing.batch);
    nand_notice(zf->dialogs, zf->last.result, text);
}

static void zf_save_settings(ZfApp* zf) {
    if(!zf_preferences(zf->storage, &zf->prefs, true))
        nand_notice(
            zf->dialogs, "Settings not saved", "Check the SD card.\nUsing session values.");
}

static void zf_prefer(ZfApp* zf, bool gpio) {
    if(zf->prefs.gpio == gpio) return;
    zf->prefs.gpio = gpio;
    zf_save_settings(zf);
}

static const char legacy_warning[] = "Check /ext/nand360.\nKeep the Xbox off.\nSee upgrade guide.";

ZF_UI_CODE static void zf_pc_review(ZfApp* zf) {
    FS_Error status = storage_common_stat(zf->storage, ZF_PC_PENDING, NULL);
    if(status != FSE_OK) {
        nand_notice(
            zf->dialogs,
            "PC write check",
            status == FSE_NOT_EXIST ? "No interrupted\nsession recorded." :
                                      "Cannot check SD.\nReinsert the card.");
        return;
    }
    char label[sizeof(zf->backup_name)], text[96];
    bool valid = zf_pc_marker(zf->storage, label, false);
    snprintf(
        text,
        sizeof(text),
        "Keep Xbox off.\n%s\n%s",
        valid ? "Backup before USB" : "Marker unreadable",
        valid ? label : "Check SD backups.");
    if(zf_choice(zf, "Check PC write", text, "Later", NULL, "Next") != DialogMessageButtonRight)
        return;
    if(zf_choice(
           zf,
           "Recovery options",
           "Keep .undo files.\nCompare to backup or\nuse Undo PC writes.",
           "Back",
           NULL,
           "Next") != DialogMessageButtonRight)
        return;
    if(zf_choice(
           zf,
           "Clear reminder?",
           "Only after review.\nNo data restored.\nBackups stay on SD.",
           "Keep",
           NULL,
           "Clear") == DialogMessageButtonRight &&
       storage_common_remove(zf->storage, ZF_PC_PENDING) != FSE_OK)
        nand_notice(zf->dialogs, "Reminder kept", "Check SD access.");
}

/* Require a contiguous block for the next mandatory allocation. Optional
 * SD batch buffers have their own fallback and never block an operation. */
ZF_UI_CODE static bool zf_preflight(ZfApp* zf, bool write, size_t block, uint64_t needed) {
    const char* error = NULL;
    char space[84];
    if(memmgr_heap_get_max_free_block() < block)
        error = "Low RAM. Close USB\nscreen sharing or\nrestart the app.";
    else if(write && zf_legacy_write_status(zf->storage) != FSE_NOT_EXIST)
        error = legacy_warning;
    else if(write && storage_common_stat(zf->storage, NAND_WRITE_PENDING, NULL) != FSE_NOT_EXIST)
        error = "Check SD card and\nSettings > Recovery\n> Check SD write.";
    else if(needed) {
        uint64_t total, available;
        if(storage_common_fs_info(zf->storage, "/ext", &total, &available) != FSE_OK)
            error = "Cannot read SD space.\nCheck the card.";
        else if(available < needed) {
            snprintf(
                space,
                sizeof(space),
                "Need %lu MiB free\nHave %lu MiB\nFree space on SD.",
                (unsigned long)((needed + 1048575) >> 20),
                (unsigned long)(available >> 20));
            error = space;
        }
    }
    if(error) nand_notice(zf->dialogs, "Preflight stopped", error);
    return !error;
}

ZF_UI_CODE static bool zf_stable(NandBus* bus) {
    uint8_t first[528], second[528];
    return nand_bus_read_page(bus, 0, first) && nand_bus_read_page(bus, 0, second) &&
           !memcmp(first, second, bus->emmc ? 512 : 528);
}

ZF_UI_CODE static bool zf_qualify(ZfApp* zf, bool retest) {
    if(!zf_preflight(zf, false, 2048, 0)) return false;
    ZfTransportProfile pins = zf_transport_profile();
    if(pins == ZfTransportSafe) {
        /* The two harnesses swap clock and reset. Never probe the other map. */
        bool gpio = zf->prefs.gpio;
        DialogMessageButton choice = zf_choice(
            zf,
            "Confirm wiring",
            "Xbox in standby\nSPI1 clock on pin 5\nGPIO clock on pin 7",
            "Back",
            gpio ? "GPIO" : "SPI1",
            gpio ? "SPI1" : "GPIO");
        if(choice != DialogMessageButtonCenter && choice != DialogMessageButtonRight) return false;
        if(choice == DialogMessageButtonRight) gpio = !gpio;
        pins = gpio ? ZfTransportFastGpio : ZfTransportSpi1;
        zf_prefer(zf, gpio);
    } else if(!retest && zf_transport_ready()) {
        return true;
    } else if(
        retest &&
        zf_choice(
            zf,
            "Retest speed?",
            pins == ZfTransportSpi1 ? "SPI1 clock on pin 5\nXbox in standby\nRead-only test" :
                                      "GPIO clock on pin 7\nXbox in standby\nRead-only test",
            "Cancel",
            NULL,
            "Test") != DialogMessageButtonRight)
        return false;

    if(retest) zf->retry_ceiling = 0;
    if(!zf_progress(
           zf,
           zf->retry_ceiling       ? "Trying lower speed" :
           pins == ZfTransportSpi1 ? "Testing SPI1 speed" :
                                     "Testing GPIO speed",
           0,
           0))
        return false;
    zf->recognized[0] = 0;
    ZfTuneResult result;
    ZfHost* host = zf_host_alloc(zf->storage, zf->keys, false);
    bool retry = zf->retry_ceiling != 0;
    bool ok = retry ?
                  zf_host_tune_below(host, pins, &result, zf->retry_ceiling, zf->retry_config) :
                  zf_host_tune(host, pins, &result);
    zf->cancelled = zf_host_cancelled(host);
    zf_host_free(host);
    furi_mutex_acquire(zf->mutex, FuriWaitForever);
    zf->links[pins] = (LinkStatus){0};
    if(ok && !zf->cancelled && zf_transport_ready())
        zf->links[pins] = (LinkStatus){
            .khz = result.clock_hz / 1000,
            .config = result.config,
            .emmc = result.emmc,
            .fallback = retry || result.fallback};
    zf_transport_label(zf);
    furi_mutex_release(zf->mutex);
    if(zf->cancelled) return false;
    if(!ok || !zf_transport_ready()) {
        nand_notice(
            zf->dialogs,
            "Speed test stopped",
            result.diagnosis ? result.diagnosis : "Retest the link.");
        return false;
    }
    zf->retry_ceiling = 0;
    if(retest) {
        char report[88];
        snprintf(
            report,
            sizeof(report),
            "%s\nRead %lu KiB/s\nBase %lu KiB/s",
            zf->transport,
            (unsigned long)(result.bytes_per_second / 1024),
            (unsigned long)(result.baseline_bytes_per_second / 1024));
        nand_notice(zf->dialogs, result.fallback ? "Slow fallback" : "Speed selected", report);
    }
    return zf_progress(zf, "Read test passed", 1, 1);
}

/* Only between read attempts, with the bus closed and no USB frame outstanding. */
ZF_UI_CODE static bool zf_slower(ZfApp* zf) {
    LinkStatus last = zf->links[zf_transport_profile()];
    zf_transport_invalidate();
    if(zf->cancelled) return false;
    if(last.khz <= 250) {
        nand_notice(
            zf->dialogs,
            "Read stopped",
            "Unstable at 250 kHz.\nCheck leads, ground\nand standby power.");
        return false;
    }
    zf->retry_config = last.config;
    zf->retry_ceiling = last.khz * 1000u;
    bool ok = zf_qualify(zf, false);
    zf->retry_ceiling = 0;
    if(ok) zf_progress(zf, "Lower speed tested", 0, 0);
    return ok && !zf->cancelled;
}

static bool zf_prepare_link(void* context) {
    return zf_qualify(context, false);
}

static bool zf_open(ZfApp* zf, NandBus* bus, NandGeometry* geometry) {
    if(!zf_prepare_link(zf) ||
       !zf_progress(
           zf, zf_transport_profile() == ZfTransportSpi1 ? "Starting SPI1" : "Starting GPIO", 0, 0))
        return false;
    uint32_t config;
    bool opened = nand_bus_open(bus, &config);
    while(!opened && !bus->config &&
          (bus->status == NAND_BUS_ERROR_CONFIG || bus->status == NAND_BUS_ERROR_TIMEOUT)) {
        if(!zf_slower(zf)) return false;
        opened = nand_bus_open(bus, &config);
    }
    if(opened) {
        zf->sector = bus->emmc ? 512 : 528;
        if(bus->emmc) {
            geometry->pages = ZF_EMMC_SECTORS;
            geometry->label = "eMMC system area";
            return true;
        }
        if(nand_geometry_from_config(config, geometry)) return true;
    }
    char report[84];
    const char* issue = bus->active                           ? "Unsupported flash" :
                        bus->status == NAND_BUS_ERROR_TIMEOUT ? "Read timed out" :
                        bus->config                           ? "Flash changed" :
                                                                "No stable config";
    snprintf(
        report,
        sizeof(report),
        "%s\nConfig %08lX\n%s",
        issue,
        (unsigned long)bus->config,
        bus->active ? "Check board type." : "Check pins & power.");
    nand_bus_close(bus);
    nand_notice(zf->dialogs, "Flash unavailable", report);
    return false;
}

static void zf_save_card_info(ZfApp* zf, const uint8_t registers[544]) {
    File* file = storage_file_alloc(zf->storage);
    char path[sizeof(ZF_ROOT "/mini_emmc_card_0000.bin")];
    bool ok = false;
    for(unsigned i = 1; file && i <= 9999; ++i) {
        snprintf(path, sizeof(path), ZF_ROOT "/mini_emmc_card_%04u.bin", i);
        if(!storage_file_open(file, path, FSAM_WRITE, FSOM_CREATE_NEW)) {
            bool exists = storage_file_get_error(file) == FSE_EXIST;
            storage_file_close(file);
            if(exists) continue;
            break;
        }
        ok = storage_file_write(file, registers, 544) == 544 && storage_file_sync(file);
        ok = storage_file_close(file) && storage_file_get_error(file) == FSE_OK && ok;
        if(!ok) storage_simply_remove(zf->storage, path);
        break;
    }
    if(file) storage_file_free(file);
    nand_notice(
        zf->dialogs,
        ok ? "Registers saved" : "Save failed",
        ok ? path : "Check microSD space and access.");
}

/* Raw probe reads include spare bytes. eMMC metadata may span two sectors. */
ZF_UI_CODE static bool zf_live_read(void* context, uint32_t offset, void* out, size_t bytes) {
    NandBus* bus = context;
    if(!bus->emmc)
        return bytes == 528 && !(offset % 528) && nand_bus_read_page(bus, offset / 528, out);
    uint8_t page[528];
    while(bytes) {
        if(!nand_bus_read_page(bus, offset / 512, page)) return false;
        size_t skip = offset % 512;
        size_t n = MIN(bytes, 512 - skip);
        memcpy(out, page + skip, n);
        out = (uint8_t*)out + n;
        offset += n;
        bytes -= n;
    }
    return true;
}

ZF_UI_CODE static void zf_detect(ZfApp* zf) {
    NandBus bus = {0};
    NandGeometry geometry = {0};
    zf->recognized[0] = 0;
    if(!zf_open(zf, &bus, &geometry)) return;
    uint8_t registers[544];
    bool card_info = false;
    if(bus.emmc && zf_progress(zf, "Read card registers", 0, 0))
        card_info = zf_emmc_card_info(&bus, registers);
    const char* board = NULL;
    if(bus.active && zf_progress(zf, "Checking board", 0, 0))
        board = zf_probe_board(
            zf_live_read, &bus, geometry.pages, bus.emmc ? 3 : geometry.spare_layout);
    if(bus.active && !zf->cancelled)
        zf_known_folder(zf->storage, zf_live_read, &bus, zf->sector, zf->recognized);
    nand_bus_close(&bus);
    if(zf->cancelled) return;
    zf->links[zf_transport_profile()].board = board;
    char report[96];
    snprintf(
        report,
        sizeof(report),
        "%s\nConfig %08lX\n%lu pages x %u bytes",
        geometry.label,
        (unsigned long)bus.config,
        (unsigned long)geometry.pages,
        bus.emmc ? 512 : 528);
    nand_notice(zf->dialogs, board ? board : "Board unknown", report);
    if(zf->recognized[0]) {
        char alias[ZfStemMax + 1];
        const char* label = zf_folder_name(zf->storage, zf->recognized, alias, false) ?
                                alias :
                                strrchr(zf->recognized, '/') + 1;
        snprintf(report, sizeof(report), "%.18s\nSelected for this\nsession.", label);
        nand_notice(zf->dialogs, "Known folder", report);
    }
    if(card_info && zf_choice(
                        zf,
                        "Save registers?",
                        "Read-only eMMC info\nCID, CSD and EXT_CSD",
                        "Skip",
                        NULL,
                        "Save") == DialogMessageButtonRight)
        zf_save_card_info(zf, registers);
}

ZF_UI_CODE static void zf_show_image(ZfApp* zf, const char* path, bool rename_first);
static void zf_session_screen(ZfApp* zf, const char* stage, const char* hint);

/* A startup hint only. No GPIO or resumed work until the user requests it. */
ZF_UI_CODE static void zf_read_hint(ZfApp* zf) {
    File* dir = storage_file_alloc(zf->storage);
    bool found = false;
    if(dir && storage_dir_open(dir, ZF_ROOT)) {
        FileInfo info;
        char name[64];
        while(storage_dir_read(dir, &info, name, sizeof(name))) {
            if(!file_info_is_dir(&info) && strlen(name) == 42 && !strncmp(name, "read-", 5) &&
               !strcmp(name + 37, ".part") && strspn(name + 5, "0123456789abcdef") == 32) {
                found = true;
                break;
            }
        }
        storage_dir_close(dir);
    }
    if(dir) storage_file_free(dir);
    furi_mutex_acquire(zf->mutex, FuriWaitForever);
    zf->partial = found;
    furi_mutex_release(zf->mutex);
    view_port_update(zf->viewport);
}

ZF_UI_CODE static bool zf_backup(ZfApp* zf, bool show_result) {
    NandBus bus = {0};
    NandGeometry geometry = {0};
    FuriString* path = furi_string_alloc();
    ZfReceipt receipt = {0};
    NandReadJob job = {0};
    bool ok = false, started = false, fresh = false;
    char original[sizeof(job.stage)] = "";
    for(;;) {
        if(!zf_open(zf, &bus, &geometry)) goto stopped;
        receipt.config = bus.config;
        bool stable = zf_stable(&bus);
        if(stable && show_result && !fresh) {
            stable = nand_read_prepare(zf->storage, &bus, geometry.pages, zf->sector, &job);
            if(!stable && job.state != NandReadBus) break;
            if(stable && *original && strcmp(original, job.stage)) {
                job.state = NandReadChanged;
                break;
            }
            if(stable && !*original) strcpy(original, job.stage);
            if(stable && job.resume && !started) {
                char text[72];
                snprintf(
                    text,
                    sizeof(text),
                    "%lu%% saved on SD\nRecheck saved pages\nbefore continuing",
                    (unsigned long)((uint64_t)job.retained * 100 / geometry.pages / zf->sector));
                DialogMessageButton choice =
                    zf_choice(zf, "Resume read?", text, "Back", "New", "Resume");
                if(choice == DialogMessageButtonCenter)
                    fresh = true;
                else if(choice != DialogMessageButtonRight)
                    goto stopped;
            }
        }
        bool staged = show_result && !fresh && job.stage[0];
        if(stable) {
            uint64_t needed = zf_space_needed(geometry.pages, zf->sector, !show_result);
            if(!zf_preflight(
                   zf,
                   !show_result,
                   show_result ? 4096 : 8704,
                   needed - (staged ? job.retained : 0)))
                goto stopped;
            started = true;
            if(staged)
                ok = nand_read_continue(
                    zf->storage,
                    &bus,
                    geometry.pages,
                    zf->sector,
                    path,
                    zf_progress,
                    zf,
                    &receipt.evidence,
                    zf_destination,
                    &job);
            else {
                ok = nand_backup_grouped_status(
                    zf->storage,
                    &bus,
                    geometry.pages,
                    zf->sector,
                    bus.emmc ? "eMMC" : "NAND",
                    path,
                    zf_progress,
                    zf,
                    &receipt.evidence,
                    zf_destination,
                    &job);
            }
            if(ok || zf->cancelled || (job.state != NandReadBus && job.state != NandReadMismatch))
                break;
        }
        nand_bus_close(&bus);
        if(!zf_slower(zf)) goto stopped;
    }
    nand_bus_close(&bus);
    const char* image = furi_string_get_cstr(path);
    if(ok || receipt.evidence.bytes) {
        ok = zf_save_receipt(zf->storage, image, &receipt);
        if(ok && job.stage[0]) {
            /* A cleanup failure leaves a resumable stage, never a missing receipt. */
            if(storage_common_remove(zf->storage, job.stage) != FSE_OK)
                nand_notice(
                    zf->dialogs,
                    "Backup verified",
                    "Receipt is saved.\nAn extra read stage\nremains on the card.");
        }
        if(ok) {
            const char* slash = strrchr(image, '/');
            if(slash && slash - image > (int)sizeof(ZF_ROOT))
                snprintf(
                    zf->backup_name, sizeof(zf->backup_name), "%.4s/%s", slash - 4, slash + 1);
            else
                snprintf(
                    zf->backup_name, sizeof(zf->backup_name), "%s", slash ? slash + 1 : image);
            char folder[NAND_SESSION_PATH];
            if(zf_group(image, folder) && strlen(folder) < sizeof(zf->recognized))
                strcpy(zf->recognized, folder);
            else
                zf->recognized[0] = 0;
            zf_finished(zf, "Backup", image);
            if(show_result) {
                DialogMessageButton next =
                    zf_choice(zf, "Saved and verified", zf->backup_name, "Done", "View", "Name");
                if(next == DialogMessageButtonCenter || next == DialogMessageButtonRight)
                    zf_show_image(zf, image, next == DialogMessageButtonRight);
            }
        } else {
            nand_notice(
                zf->dialogs,
                "Receipt not saved",
                "Check microSD space.\nRestore unavailable.\nKeep the image.");
        }
    } else if(zf->cancelled) {
        nand_notice(
            zf->dialogs,
            "Backup cancelled",
            job.stage[0] && !fresh ?
                "No verified backup.\nRead again to check\nfor a saved part." :
                "No verified backup.\nNo console writes.");
    } else {
        bool changed = job.state == NandReadChanged;
        nand_notice(
            zf->dialogs,
            "Backup stopped",
            changed ? "Saved data differs.\nCheck console or\nchoose New." :
                      "SD check failed.\nCheck free space\nand card health.");
    }
stopped:
    if(bus.active) nand_bus_close(&bus);
    furi_string_free(path);
    if(show_result) zf_read_hint(zf);
    return ok && !zf->cancelled;
}

static void zf_compare(ZfApp* zf, const char* path) {
    NandBus bus = {0};
    NandGeometry geometry = {0};
    File* file = storage_file_alloc(zf->storage);
    if(!file) {
        nand_notice(zf->dialogs, "Compare stopped", "Not enough memory.");
        return;
    }
    if(!storage_file_open(file, path, FSAM_READ, FSOM_OPEN_EXISTING) ||
       storage_file_get_error(file) != FSE_OK) {
        nand_notice(zf->dialogs, "Compare stopped", "Could not open image.");
    } else if(zf_open(zf, &bus, &geometry)) {
        uint32_t page;
        ZfCompareResult result;
        while((result = zf_compare_detail(file, &bus, geometry.pages, zf_progress, zf, &page)) ==
                  ZfCompareBus &&
              !zf->cancelled) {
            nand_bus_close(&bus);
            if(!zf_slower(zf)) break;
            if(!storage_file_seek(file, 0, true) || storage_file_get_error(file) != FSE_OK) {
                result = ZfCompareSd;
                break;
            }
            if(!zf_open(zf, &bus, &geometry)) break;
        }
        if(!storage_file_close(file) || storage_file_get_error(file) != FSE_OK)
            result = ZfCompareSd;
        nand_bus_close(&bus);
        if(zf->cancelled) result = ZfCompareCancelled;
        if(result == ZfCompareMatch) {
            zf_transfer(zf, "Compare flash bytes", geometry.pages, geometry.pages, zf->sector);
            zf_finished(zf, "Match", path);
            nand_notice(zf->dialogs, "Images match", "All bytes match.");
        } else if(result == ZfCompareMismatch) {
            char text[80];
            snprintf(
                text,
                sizeof(text),
                "First difference\nPage %lu\nNo changes made.",
                (unsigned long)page);
            nand_notice(zf->dialogs, "Images differ", text);
        } else {
            nand_notice(
                zf->dialogs,
                "Compare stopped",
                result == ZfCompareSize      ? "Size mismatch.\nChoose a full dump." :
                result == ZfCompareCancelled ? "Cancelled.\nNo result." :
                result == ZfCompareBus       ? "Console read failed.\nCheck pins and power." :
                                               "SD read failed.\nReopen the file.");
        }
    }
    if(storage_file_is_open(file)) storage_file_close(file);
    storage_file_free(file);
}

static void zf_kernel_label(const ZfProbe* probe, char out[14]) {
    uint16_t a = probe->cf[0] == probe->cg[0] ? probe->cf[0] : 0;
    uint16_t b = probe->cf[1] == probe->cg[1] ? probe->cf[1] : 0;
    if(a && b && a != b)
        snprintf(out, 14, "%u/%u", a, b);
    else if(a || b)
        snprintf(out, 14, "%u", a ? a : b);
    else
        strcpy(out, "unknown");
}

/* Both views use the already-open, read-only preflight inputs. Never infer
 * console identity from geometry, a folder name or a matching kernel. */
ZF_UI_CODE static const char* zf_check_source(
    void* context,
    const NandProgramIo* io,
    uint32_t config,
    uint64_t bytes,
    const uint8_t digest[32]) {
    ZfApp* zf = context;
    NandProgramPlan plan;
    if(!nand_program_plan(config, bytes, 0, &plan) || plan.pages != plan.total_pages)
        return "Different flash size";
    const char* error = zf_file_check(zf->storage, zf->file, io, config, bytes, digest);
    if(error) return error;
    /* Imports already performed this same region check. */
    if(zf->file->action == ZfRestore) {
        error = zf_console_match(io, &plan);
        if(error) return error;
    }
    if(!zf_progress(zf, "Compare console", 0, 0)) return "Cancelled";
    ZfProbe live;
    if(!zf_target_info(io, &plan, &live)) return "Console read failed";
    const ZfProbe* sd = &zf->file->probe;
    if((sd->have_layout && sd->layout != plan.layout) ||
       (live.have_layout && live.layout != plan.layout))
        return "Layout mismatch";
    bool different = sd->have_smc && live.have_smc && sd->smc.family != live.smc.family;
    char text[100], source[14], target[14];
    snprintf(
        text,
        sizeof(text),
        "SD    %s %uM\nXbox %s %uM\n%s",
        sd->have_smc ? sd->smc.family_name : "?",
        (unsigned)(sd->image.data_bytes >> 20),
        live.have_smc ? live.smc.family_name : "?",
        (unsigned)(live.image.data_bytes >> 20),
        different ? "Board mismatch" :
        plan.emmc ? "eMMC region matches" :
                    "NAND region matches");
    if(different) {
        nand_notice(zf->dialogs, "Board mismatch", text);
        return "Check motherboard";
    }
    if(zf_choice(zf, "SD vs Xbox", text, "Cancel", NULL, "Next") != DialogMessageButtonRight)
        return "Cancelled";
    zf_kernel_label(sd, source);
    zf_kernel_label(&live, target);
    snprintf(
        text,
        sizeof(text),
        "SD    %s\nXbox %s\n%s",
        source,
        target,
        !sd->have_smc || !live.have_smc ? "Board unconfirmed" :
        strcmp(source, target)          ? "Builds differ" :
                                          "Same Xbox only");
    if(zf_choice(zf, "Kernel slots", text, "Cancel", NULL, "Back up") != DialogMessageButtonRight)
        return "Cancelled";
    return NULL;
}

ZF_UI_CODE static bool zf_write_preview(void* ctx, const NandProgramPlan* plan, uint32_t changed) {
    ZfApp* zf = ctx;
    uint32_t units = plan->pages / plan->block_pages;
    uint32_t seconds = zf_forecast_write(&zf->forecast, changed, units);
    char time[28] = "Time unavailable", text[92];
    if(seconds)
        snprintf(
            time,
            sizeof(time),
            "Est. %lu:%02lu left",
            (unsigned long)seconds / 60,
            (unsigned long)seconds % 60);
    snprintf(
        text,
        sizeof(text),
        "Write %lu %s\nSkip %lu of %lu\n%s",
        (unsigned long)changed,
        plan->emmc ? "sectors" : "blocks",
        (unsigned long)(units - changed),
        (unsigned long)units,
        time);
    return zf_choice(zf, "Write preview", text, "Cancel", NULL, "Next") ==
           DialogMessageButtonRight;
}

static bool zf_review_progress(void* context, uint32_t done, uint32_t total) {
    return zf_progress(context, "Check recovery file", done, total);
}

static void zf_view_mode(ZfApp* zf, bool viewing) {
    furi_mutex_acquire(zf->mutex, FuriWaitForever);
    zf->viewing = viewing;
    furi_mutex_release(zf->mutex);
    view_port_update(zf->viewport);
}

ZF_UI_CODE static void zf_verify_image(ZfApp* zf, ZfFile* file) {
    if(!zf_preflight(zf, false, 2048, 0)) return;
    zf_view_mode(zf, false);
    zf_progress(zf, "Opening SD image", 0, 0);
    zf->sector = file->probe.image.format == NandImageRaw ? 528 : 512;
    ZfScan scan;
    const char* error = zf_scan(zf->storage, file, &scan, zf_progress, zf);
    if(!error && scan.receipt) file->verification_failed = !scan.hash_match;
    if(error) {
        nand_notice(zf->dialogs, "Scan stopped", error);
    } else {
        char report[120], blocks[36];
        if(!scan.raw)
            strcpy(blocks, "No spare bytes");
        else if(!scan.layout_known)
            strcpy(blocks, "Layout unknown");
        else if(scan.bad_blocks)
            snprintf(
                blocks,
                sizeof(blocks),
                "Bad blocks %lu\nFirst block %lu",
                (unsigned long)scan.bad_blocks,
                (unsigned long)scan.first_bad);
        else
            strcpy(blocks, "No marked blocks");
        const char* receipt = file->invalid_receipt ? "Invalid receipt" :
                              !scan.receipt         ? "No receipt" :
                              scan.hash_match       ? "Receipt matches" :
                                                      "Receipt mismatch";
        char ecc[28];
        if(scan.raw)
            snprintf(ecc, sizeof(ecc), "ECC errors %lu", (unsigned long)scan.ecc_errors);
        else
            strcpy(ecc, "ECC unavailable");
        snprintf(
            report,
            sizeof(report),
            "%s\n%s\n%s\n%s",
            receipt,
            ecc,
            blocks,
            scan.metadata ? "Headers found" : "Check image headers");
        zf_finished(
            zf, scan.receipt ? (scan.hash_match ? "Hash OK" : "Hash err") : "SD scan", file->path);
        bool issues = file->invalid_receipt || (scan.receipt && !scan.hash_match) ||
                      !scan.metadata || scan.ecc_errors || scan.bad_blocks || !scan.layout_known;
        nand_notice(zf->dialogs, issues ? "Check SD image" : "Scan complete", report);
        if(zf_choice(zf, "SHA-256", "View full digest?\nSD file only", "Done", NULL, "Show") ==
           DialogMessageButtonRight) {
            char* next = report;
            for(unsigned i = 0; i < 32; ++i) {
                if(i && !(i % 8)) *next++ = '\n';
                snprintf(next, 3, "%02x", scan.digest[i]);
                next += 2;
            }
            nand_notice(zf->dialogs, "SHA-256", report);
        }
    }
    zf->cancelled = false;
    zf_view_mode(zf, true);
}

/* A pre-write backup already has independent console-read evidence in its
 * bound write record. Recover that evidence only after hashing the whole file. */
ZF_UI_CODE static void zf_recovery_receipt(ZfApp* zf, const char* path) {
    NandWriteRecord r;
    if(!nand_write_find_backup(zf->storage, path, &r)) {
        nand_notice(
            zf->dialogs,
            "No recovery record",
            "Keep the backup and\nits write record.\nRestore unavailable.");
        return;
    }
    if(zf_choice(
           zf,
           "Verify recovery backup?",
           "Check the full file.\nNo console writes.\nKeep the write record.",
           "Back",
           NULL,
           "Verify") != DialogMessageButtonRight)
        return;
    NandProgramPlan plan;
    bool ok = nand_program_plan(r.config, r.source_bytes, r.data_offset, &plan) &&
              nand_write_check_backup(zf->storage, &r, zf_review_progress, zf) ==
                  NandWriteBackupOk;
    if(ok) {
        ZfReceipt receipt = {
            .config = r.config, .evidence = {.bytes = plan.total_pages * plan.sector}};
        memcpy(receipt.evidence.sha256, r.backup_sha256, 32);
        ok = zf_save_receipt(zf->storage, path, &receipt);
    }
    nand_notice(
        zf->dialogs,
        ok ? "Recovery backup verified" : "Check stopped",
        ok ? "Receipt saved.\nReview pending write\nbefore restoration." :
             "No restore approved.\nKeep the image and\nits write record.");
}

static bool zf_group(const char* path, char dir[NAND_SESSION_PATH]) {
    const char* slash = strrchr(path, '/');
    if(!slash || (size_t)(slash - path) >= NAND_SESSION_PATH) return false;
    memcpy(dir, path, slash - path);
    dir[slash - path] = 0;
    return zf_folder_path(dir);
}

typedef enum {
    FileBack,
    FileCompare,
    FileRename,
    FileWrite,
    FileExplain,
    FileScan,
    FileNameConsole,
    FileMap,
    FileDiff,
    FileRecovery
} FileChoice;
typedef struct {
    ViewDispatcher* dispatcher;
    uint32_t choice;
} FileDialog;

static void zf_select(void* context, uint32_t index) {
    FileDialog* dialog = context;
    dialog->choice = index;
    view_dispatcher_stop(dialog->dispatcher);
}

static bool zf_modal_back(void* context) {
    UNUSED(context);
    return false;
}

static void zf_modal(ZfApp* zf, FileDialog* dialog, View* view) {
    dialog->dispatcher = view_dispatcher_alloc();
    view_dispatcher_set_navigation_event_callback(dialog->dispatcher, zf_modal_back);
    view_dispatcher_add_view(dialog->dispatcher, 0, view);
    view_dispatcher_attach_to_gui(dialog->dispatcher, zf->gui, ViewDispatcherTypeFullscreen);
    view_dispatcher_switch_to_view(dialog->dispatcher, 0);
    view_dispatcher_run(dialog->dispatcher);
    view_dispatcher_remove_view(dialog->dispatcher, 0);
    view_dispatcher_free(dialog->dispatcher);
}

ZF_UI_CODE static void zf_settings(ZfApp* zf) {
    unsigned selected = 1;
    ZfPreferences* p = &zf->prefs;
    for(;;) {
        Submenu* menu = submenu_alloc();
        FileDialog dialog = {0};
        submenu_set_header(menu, "Preferences");
        submenu_add_item(menu, p->gpio ? "Suggest GPIO" : "Suggest SPI1", 1, zf_select, &dialog);
        submenu_add_item(
            menu, p->remember ? "Open last folder" : "Open NAND folder", 2, zf_select, &dialog);
        submenu_add_item(
            menu, p->details ? "Detailed progress" : "Simple progress", 3, zf_select, &dialog);
        submenu_add_item(
            menu, p->vibrate ? "Vibrate on finish" : "Silent finish", 4, zf_select, &dialog);
        submenu_set_selected_item(menu, selected);
        zf_modal(zf, &dialog, submenu_get_view(menu));
        submenu_free(menu);
        selected = dialog.choice;
        if(!selected) break;
        if(selected == 1) p->gpio ^= 1;
        if(selected == 2) {
            p->remember ^= 1;
            memset(p->directory, 0, sizeof(p->directory));
        }
        if(selected == 3) p->details ^= 1;
        if(selected == 4) p->vibrate ^= 1;
        zf_save_settings(zf);
    }
}

static FileChoice zf_image_actions(ZfApp* zf, const ZfFile* file) {
    FileDialog dialog = {0};
    Submenu* menu = submenu_alloc();
    submenu_set_header(menu, "Image actions");
    submenu_add_item(menu, "Verify SD image", FileScan, zf_select, &dialog);
    if(file->action != ZfRestore && !strncmp(strrchr(file->path, '/') + 1, "prewrite_backup_", 16))
        submenu_add_item(menu, "Verify recovery backup", FileRecovery, zf_select, &dialog);
    if(file->probe.image.format == NandImageRaw)
        submenu_add_item(menu, "NAND block map", FileMap, zf_select, &dialog);
    submenu_add_item(menu, "Compare SD images", FileDiff, zf_select, &dialog);
    char dir[NAND_SESSION_PATH];
    if(zf_group(file->path, dir))
        submenu_add_item(menu, "Name console", FileNameConsole, zf_select, &dialog);
    if(file->action != ZfInspect)
        submenu_add_item(menu, "Compare to console", FileCompare, zf_select, &dialog);
    if(zf_can_rename(file))
        submenu_add_item(menu, "Rename backup", FileRename, zf_select, &dialog);
    if(!zf_file_block_reason(file))
        submenu_add_item(
            menu,
            file->action == ZfRestore ? "Restore backup" : "Write external BIN",
            FileWrite,
            zf_select,
            &dialog);
    else
        submenu_add_item(menu, "Why no restore?", FileExplain, zf_select, &dialog);
    zf_modal(zf, &dialog, submenu_get_view(menu));
    submenu_free(menu);
    return dialog.choice;
}

static bool zf_validate_name(const char* text, FuriString* error, void* context) {
    UNUSED(context);
    if(zf_valid_stem(text)) return true;
    furi_string_set_str(error, "Use a new\nname with\nA-Z 0-9 - _\nor spaces.");
    return false;
}

static void zf_name_entered(void* context) {
    zf_select(context, FileRename);
}

ZF_UI_CODE static bool zf_input_name(ZfApp* zf, char* stem, const char* title) {
    FileDialog dialog = {0};
    TextInput* input = text_input_alloc();
    text_input_set_header_text(input, title);
    text_input_set_validator(input, zf_validate_name, NULL);
    text_input_set_result_callback(input, zf_name_entered, &dialog, stem, ZfStemMax + 1, true);
    zf_modal(zf, &dialog, text_input_get_view(input));
    text_input_free(input);
    return dialog.choice == FileRename && zf_valid_stem(stem);
}

ZF_UI_CODE static bool zf_name_console(ZfApp* zf, const char* path) {
    char dir[NAND_SESSION_PATH], stem[ZfStemMax + 1] = {0};
    if(!zf_group(path, dir)) return false;
    if(!zf_folder_name(zf->storage, dir, stem, false)) stem[0] = 0;
    if(!zf_input_name(zf, stem, "Console name")) return false;
    char check[sizeof(stem)];
    bool ok = zf_folder_name(zf->storage, dir, stem, true) &&
              zf_folder_name(zf->storage, dir, check, false) && !strcmp(stem, check);
    nand_notice(
        zf->dialogs, ok ? "Console named" : "Name not saved", ok ? stem : "Check SD card.");
    return ok;
}

static bool zf_rename_progress(void* context, uint32_t done, uint32_t total) {
    return zf_progress(context, "Copy & check backup", done, total);
}

ZF_UI_CODE static bool zf_edit_name(ZfApp* zf, const ZfFile* file) {
    if(storage_common_stat(zf->storage, ZF_PC_PENDING, NULL) != FSE_NOT_EXIST) {
        zf_pc_review(zf);
        return false;
    }
    if(!zf_can_rename(file)) {
        nand_notice(zf->dialogs, "Cannot rename", "Reopen the backup\nand check receipt.");
        return false;
    }
    const char* name = strrchr(file->path, '/') + 1;
    const char* ext = strrchr(name, '.');
    char stem[ZfStemMax + 1] = {0};
    if((size_t)(ext - name) <= ZfStemMax) memcpy(stem, name, ext - name);
    if(!zf_input_name(zf, stem, "Name (no extension)") ||
       (strlen(stem) == (size_t)(ext - name) && !strncmp(stem, name, strlen(stem))))
        return false;
    zf_view_mode(zf, false);
    zf->cancelled = false;
    const char* error = zf_rename_backup(zf->storage, file, stem, zf_rename_progress, zf);
    char result[sizeof(stem) + sizeof(".emmc")];
    snprintf(result, sizeof(result), "%s%s", stem, ext);
    nand_notice(zf->dialogs, error ? "Check backup" : "Backup renamed", error ? error : result);
    return true; /* Reopen the picker even if the move had an uncertain result. */
}

/* The file stays open until the USB worker has stopped. No console probe,
 * receipt creation or writable session is needed to read an existing backup. */
static bool zf_check_capture(void* context, uint32_t done, uint32_t total) {
    return zf_progress(context, "Check captured BIN", done, total);
}

ZF_UI_CODE static void zf_capture_image(ZfApp* zf, const ZfCaptureTarget* target) {
    uint32_t pages = target->mib * 2048u;
    uint32_t sector = (target->config >> 28) == 0xc ? 512u : 528u;
    uint64_t bytes = (uint64_t)pages * sector;
    uint64_t space = bytes + (1u << 20);
#if !NAND_PUB_HAS_EXCLUSIVE_RENAME
    space += bytes; /* The staged and published files coexist during verification. */
#endif
    if(!zf_preflight(zf, false, 6144, space)) return;
    ZfCapture capture = {.pages = pages, .sector = sector};
    char stage[48], final[48];
    const char* error;
    {
        error = zf_capture_start(zf->storage, &capture, stage, final);
        if(!error) {
            snprintf(zf->backup_name, sizeof(zf->backup_name), "%s", strrchr(final, '/') + 1);
            zf_session_screen(zf, "PC: Write NAND", "Full image only");
            error = zf_usb_capture_run(zf->storage, zf->keys, NULL, target->config, &capture);
            furi_mutex_acquire(zf->mutex, FuriWaitForever);
            zf->hint = NULL;
            furi_mutex_release(zf->mutex);
        }
        if(capture.output)
            error = zf_capture_finish(
                zf->storage, &capture, stage, final, error, zf_check_capture, zf);
    }
    if(error)
        nand_notice(zf->dialogs, "Capture stopped", error);
    else {
        zf_finished(zf, "Captured", final);
        char text[84];
        snprintf(
            text, sizeof(text), "%s\nUSB data matches SD\nExternal BIN only", zf->backup_name);
        nand_notice(zf->dialogs, "Saved in app data", text);
    }
    zf->cancelled = true;
}

ZF_UI_CODE static void zf_share_image(ZfApp* zf, const ZfFile* file, uint32_t config) {
    if(!zf_preflight(zf, false, 6144, 0)) return;
    File* source = storage_file_alloc(zf->storage);
    const char* error = "Cannot read SD file.";
    if(source) {
        if(storage_file_open(source, file->path, FSAM_READ, FSOM_OPEN_EXISTING) &&
           storage_file_get_error(source) == FSE_OK) {
            const char* name = strrchr(file->path, '/') + 1;
            if(strlen(name) <= 14)
                snprintf(zf->backup_name, sizeof(zf->backup_name), "%.14s", name);
            else
                snprintf(
                    zf->backup_name, sizeof(zf->backup_name), "...%s", name + strlen(name) - 12);
            zf->completed = (ZfMeter){0};
            zf_session_screen(zf, "Read-only SD file", "PC: choose Read NAND");
            const NandImageInfo* image = &file->probe.image;
            error = zf_usb_image_run(
                zf->storage,
                zf->keys,
                source,
                config,
                image->pages,
                image->format == NandImageRaw ? 528 : 512);
        }
        if(!storage_file_close(source) || storage_file_get_error(source) != FSE_OK)
            error = "Check the SD card.\nVerify the PC copy.";
        storage_file_free(source);
    }
    if(error)
        nand_notice(zf->dialogs, "SD share stopped", error);
    else if(zf->completed.total) {
        zf_finished(zf, "USB sent", file->path);
        if(zf->action == ZfActionUsbBench) zf_last(zf);
    }
    zf->cancelled = true; /* End the share and return to Read, not the file picker. */
}

/* The viewer owns no bus. Only a deliberate action followed by a separate
 * confirmation may connect to the console. Never default to writing on OK. */
ZF_UI_CODE static void zf_inspect_map(ZfApp*, const ZfFile*, bool);

ZF_UI_CODE static void zf_show_image(ZfApp* zf, const char* path, bool rename_first) {
    /* One modal viewer per FAP. Reserve it with the app instead of asking
     * for another contiguous heap block while USB screen streaming is active.
     * zf_file_open clears the complete buffer before parsing each image. */
    ZfFile* file = &preview;
    const char* error = zf_file_open(zf->storage, path, file);
    if(error) {
        nand_notice(zf->dialogs, "Cannot open image", error);
        return;
    }
    if(rename_first) {
        char dir[NAND_SESSION_PATH];
        if(zf_group(path, dir) ? zf_name_console(zf, path) : zf_edit_name(zf, file)) return;
    }
    zf->file = file;
    zf_view_mode(zf, true);
    InputKey key;
    while(furi_message_queue_get(zf->keys, &key, FuriWaitForever) == FuriStatusOk) {
        if(key == InputKeyBack) break;
        if(key != InputKeyOk) {
            int delta = key == InputKeyUp    ? -1 :
                        key == InputKeyDown  ? 1 :
                        key == InputKeyLeft  ? -ZfVisibleRows :
                        key == InputKeyRight ? ZfVisibleRows :
                                               0;
            furi_mutex_acquire(zf->mutex, FuriWaitForever);
            zf_scroll(file, delta);
            furi_mutex_release(zf->mutex);
            view_port_update(zf->viewport);
            continue;
        }
        if(zf->action == ZfActionSdExport || zf->action == ZfActionUsbBench) {
            uint32_t config = zf_file_usb_config(file);
            if(!config) {
                nand_notice(
                    zf->dialogs,
                    "Cannot share",
                    "Use a complete raw\nNAND or a 48 MiB\neMMC system image.");
                continue;
            }
            zf_view_mode(zf, false);
            zf_share_image(zf, file, config);
            break;
        }
        bool prepare = zf->action == ZfActionSdWrite;
        bool recovery = prepare && file->action != ZfRestore &&
                        !strncmp(strrchr(file->path, '/') + 1, "prewrite_backup_", 16);
        FileChoice choice = recovery ? FileRecovery :
                            prepare  ? FileWrite :
                                       zf_image_actions(zf, file);
        if(choice == FileRecovery) {
            zf_view_mode(zf, false);
            zf_recovery_receipt(zf, file->path);
            const char* error = zf_file_open(zf->storage, path, file);
            if(error) {
                nand_notice(zf->dialogs, "Cannot reopen", error);
                break;
            }
            zf->cancelled = false;
            zf_view_mode(zf, true);
            continue;
        }
        if(choice == FileExplain || choice == FileWrite) {
            const char* reason = zf_file_block_reason(file);
            if(reason) {
                nand_notice(zf->dialogs, "Cannot write", reason);
                continue;
            }
        }
        if(choice == FileMap || choice == FileDiff) {
            zf_view_mode(zf, false);
            zf_inspect_map(zf, file, choice == FileDiff);
            zf->cancelled = false;
            zf_view_mode(zf, true);
            continue;
        }
        if(choice == FileScan) {
            zf_verify_image(zf, file);
            continue;
        }
        if(choice == FileNameConsole) {
            zf_name_console(zf, file->path);
            continue;
        }
        if(choice == FileRename) {
            if(zf_edit_name(zf, file)) break;
            continue;
        }
        if(choice == FileCompare) {
            if(zf_choice(
                   zf,
                   "Compare to Xbox?",
                   "Read-only check\nXbox in standby\nSPI connected",
                   "Cancel",
                   NULL,
                   "Compare") != DialogMessageButtonRight)
                continue;
            zf_view_mode(zf, false);
            zf_compare(zf, path);
            break;
        }
        if(choice != FileWrite || (file->action != ZfRestore && file->action != ZfImport))
            continue;
        zf_view_mode(zf, false);
        zf->sector = file->probe.image.format == NandImageRaw ? 528 : 512;
        if(storage_common_stat(zf->storage, ZF_PC_PENDING, NULL) != FSE_NOT_EXIST) {
            zf_pc_review(zf);
            break;
        }
        if(!zf_preflight(
               zf, true, 4096, zf_space_needed(file->probe.image.pages, zf->sector, false))) {
            zf_view_mode(zf, true);
            continue;
        }
        zf->completed = (ZfMeter){0};
        zf->forecast = (ZfForecast){0};
        if(nand_program_action_previewed(
               zf->storage,
               zf->dialogs,
               path,
               0,
               true,
               zf_progress,
               zf,
               zf_check_source,
               zf_prepare_link,
               zf_write_preview))
            zf_finished(zf, "Verified", path);
        break;
    }
    zf_view_mode(zf, false);
    zf->file = NULL;
}

/* Read at most one page of names into RAM. Keep the selected name itself:
 * rescanning by index after a card change could open a different image. */
enum {
    PickCount = 6,
    PickNext = PickCount + 1,
    PickPrev,
    PickParent
};

ZF_UI_CODE static bool zf_pick_image(
    ZfApp* zf,
    char* directory,
    unsigned* offset,
    unsigned* selected,
    bool* library,
    char* path) {
    /* This frame is gone before the viewer or any write preflight starts. */
    bool consoles = zf->action == ZfActionLibrary && !zf->picking_second;
    char names[PickCount][NAND_SESSION_PATH];
    bool folders[PickCount];
    for(;;) {
        File* dir = storage_file_alloc(zf->storage);
        bool ok = dir && storage_dir_open(dir, directory);
        unsigned count = 0, skip = *offset;
        bool more = false;
        FileInfo info;
        char name[NAND_SESSION_PATH];
        while(ok && storage_dir_read(dir, &info, name, sizeof(name))) {
            bool folder = file_info_is_dir(&info);
            if(name[0] == '.' || (!folder && !zf_image_candidate(name, info.size))) continue;
            int n = snprintf(path, NAND_SESSION_PATH, "%s/%s", directory, name);
            if(n <= 0 || n >= (int)NAND_SESSION_PATH || !nand_session_source_valid(path)) continue;
            if(consoles && folder && *library && !zf_folder_path(path)) continue;
            if(consoles && *library != folder) continue;
            if(skip) {
                --skip;
                continue;
            }
            if(count == PickCount) {
                more = true;
                break;
            }
            folders[count] = folder;
            strcpy(names[count++], path);
        }
        if(ok) {
            FS_Error error = storage_file_get_error(dir);
            ok = storage_dir_close(dir) && (error == FSE_OK || error == FSE_NOT_EXIST);
        }
        if(dir) storage_file_free(dir);
        if(!ok) {
            nand_notice(zf->dialogs, "Cannot browse", "Check the SD card.");
            break;
        }
        if(!count && *offset) {
            *offset = *selected = 0;
            continue;
        }
        if(consoles && *library && !count) {
            nand_notice(
                zf->dialogs,
                "No consoles yet",
                "Use Console to SD.\nFor other files use\nOpen SD image.");
            break;
        }
        Submenu* menu = submenu_alloc();
        FileDialog dialog = {0};
        bool root = !strcmp(directory, "/ext");
        const char* title = root ? "SD card" : strrchr(directory, '/') + 1;
        if(*library) title = count ? "SD images" : "No images here";
        if(consoles && *library)
            title = "My consoles";
        else if(zf->picking_second)
            title = zf->action == ZfActionHealth ? "Older backup" : "Second image";
        else if(zf->action == ZfActionHealth)
            title = "Current backup";
        else if(zf->action == ZfActionDiff)
            title = "First image";
        submenu_set_header(menu, title);
        for(unsigned i = 0; i < count; ++i) {
            const char* slash = strrchr(names[i], '/');
            const char* label = folders[i] ? slash : slash + 1;
            char alias[ZfStemMax + 1], display[ZfStemMax + 10];
            if(folders[i] && zf_folder_name(zf->storage, names[i], alias, false)) {
                snprintf(display, sizeof(display), "/%s [%.4s]", alias, slash + strlen(slash) - 4);
                label = display;
            }
            submenu_add_item(menu, label, i + 1, zf_select, &dialog);
        }
        if(more) submenu_add_item(menu, "Next page >", PickNext, zf_select, &dialog);
        if(*offset) submenu_add_item(menu, "< Previous page", PickPrev, zf_select, &dialog);
        if(!root && !(consoles && *library))
            submenu_add_item(
                menu,
                *library ? "Browse SD card" : "Up one folder",
                PickParent,
                zf_select,
                &dialog);
        if(!count && root) submenu_add_item(menu, "Empty - Back", 0, zf_select, &dialog);
        if(*selected && *selected <= count) submenu_set_selected_item(menu, *selected);
        zf_modal(zf, &dialog, submenu_get_view(menu));
        submenu_free(menu);
        unsigned choice = dialog.choice;
        if(!choice) break;
        *selected = 0;
        if(choice == PickNext)
            *offset += PickCount;
        else if(choice == PickPrev)
            *offset -= PickCount;
        else if(choice == PickParent) {
            bool grouped = zf_folder_path(directory);
            *strrchr(directory, '/') = 0;
            *library = grouped;
            *offset = 0;
        } else if(choice <= count) {
            strcpy(path, names[choice - 1]);
            if(!folders[choice - 1] || (consoles && *library)) {
                *selected = choice;
                return true;
            }
            strcpy(directory, path);
            *library = false;
            *offset = 0;
        }
    }
    return false;
}

ZF_UI_CODE static void zf_inspect_map(ZfApp* zf, const ZfFile* file, bool compare) {
    char other[NAND_SESSION_PATH];
    if(compare) {
        char directory[NAND_SESSION_PATH] = ZF_ROOT;
        unsigned offset = 0, selected = 0;
        bool library = storage_common_stat(zf->storage, directory, NULL) == FSE_OK;
        if(!library) strcpy(directory, "/ext");
        zf->picking_second = true;
        bool picked = zf_pick_image(zf, directory, &offset, &selected, &library, other);
        zf->picking_second = false;
        if(!picked) return;
    }
    zf->sector = file->probe.image.format == NandImageRaw ? 528 : 512;
    ZfMap map;
    const char* error = zf_map(zf->storage, file, compare ? other : NULL, &map, zf_progress, zf);
    if(error) {
        nand_notice(zf->dialogs, "Scan stopped", error);
        return;
    }
    char report[128];
    if(compare) {
        uint64_t bytes = file->probe.image.file_bytes;
        unsigned same = (bytes - map.different_bytes) * 10000 / bytes;
        snprintf(
            report,
            sizeof(report),
            "Board %s\nKernel %s\n%u %s differ",
            map.board,
            map.kernel,
            map.changed,
            map.logical ? "groups" : "blocks");
        zf_finished(zf, map.changed ? "SD diff" : "SD match", file->path);
        DialogMessageButton button = zf_choice(
            zf, map.changed ? "Images differ" : "Images match", report, "Done", "Details", "Map");
        if(button == DialogMessageButtonCenter) {
            snprintf(
                report,
                sizeof(report),
                "%u.%02u%% identical\nSame size\nConsole data %s",
                same / 100,
                same % 100,
                map.identity);
            nand_notice(zf->dialogs, "Raw comparison", report);
            if(map.changed) {
                snprintf(
                    report,
                    sizeof(report),
                    "First page %lu\nData %lu bytes\nSpare %lu bytes",
                    (unsigned long)map.first_page,
                    (unsigned long)(map.different_bytes - map.spare_bytes),
                    (unsigned long)map.spare_bytes);
                button = zf_choice(zf, "Differences", report, "Done", NULL, "Map");
            }
        }
        if(button != DialogMessageButtonRight) {
            free(map.flags);
            return;
        }
        if(map.changed) map.selected = map.first_page / map.block_pages;
    } else
        zf_finished(zf, "Block map", file->path);

    if(!map.logical)
        snprintf(
            report,
            sizeof(report),
            "B Bad %u   E ECC %u\nR Likely remaps %u\n%s",
            map.bad,
            map.errors,
            map.remaps,
            compare ? "+ Changed bytes" : ". No flags");
    else
        snprintf(
            report,
            sizeof(report),
            "Groups of %u pages\n%s\n%s",
            map.block_pages,
            zf->sector == 512 ? "No spare or ECC" : "E ECC, no layout",
            compare ? "+ Changed bytes" : ". No flags");
    nand_notice(zf->dialogs, "Block map", report);
    furi_mutex_acquire(zf->mutex, FuriWaitForever);
    zf->map = &map;
    furi_mutex_release(zf->mutex);
    view_port_update(zf->viewport);
    InputKey key;
    while(furi_message_queue_get(zf->keys, &key, FuriWaitForever) == FuriStatusOk &&
          key != InputKeyBack) {
        if(key == InputKeyOk) {
            unsigned flags = map.flags[map.selected], start = map.selected * map.block_pages;
            snprintf(
                report,
                sizeof(report),
                "Pages %u-%u\n%s%s%s\n%s",
                start,
                start + map.block_pages - 1,
                flags & ZfBad ? "Bad " : "",
                flags & ZfEcc ? "ECC " : "",
                flags & ZfRemap            ? "Likely remap" :
                !(flags & (ZfBad | ZfEcc)) ? (map.logical ? "No marker check" : "No flags") :
                                             "",
                !compare          ? "" :
                flags & ZfChanged ? "Bytes differ" :
                                    "Bytes match");
            nand_notice(zf->dialogs, "First image", report);
            continue;
        }
        bool jump = key == InputKeyUp || key == InputKeyDown;
        unsigned delta = key == InputKeyLeft || key == InputKeyUp ? map.blocks - 1 : 1;
        unsigned next = (map.selected + delta) % map.blocks;
        if(jump) {
            while(next != map.selected && !map.flags[next])
                next = (next + delta) % map.blocks;
            if(next == map.selected) next = (next + 64 * delta) % map.blocks;
        }
        furi_mutex_acquire(zf->mutex, FuriWaitForever);
        map.selected = next;
        furi_mutex_release(zf->mutex);
        view_port_update(zf->viewport);
    }
    furi_mutex_acquire(zf->mutex, FuriWaitForever);
    zf->map = NULL;
    furi_mutex_release(zf->mutex);
    free(map.flags);
}

/* Inspect one console at a time. Prefer the conventional Original image,
 * otherwise describe the first available dump without attributing provenance. */
ZF_UI_CODE static bool zf_console_card(ZfApp* zf, const char* folder) {
    char path[NAND_SESSION_PATH] = "", name[NAND_SESSION_PATH];
    unsigned count = 0;
    bool original = false;
    File* dir = storage_file_alloc(zf->storage);
    bool ok = dir && storage_dir_open(dir, folder);
    FileInfo info;
    while(ok && storage_dir_read(dir, &info, name, sizeof(name))) {
        if(file_info_is_dir(&info) || name[0] == '.' || !zf_image_candidate(name, info.size))
            continue;
        size_t base = strlen(folder);
        if(base + 1 + strlen(name) >= sizeof(path)) continue;
        bool first = !strcmp(name, "Original.nand") || !strcmp(name, "Original.emmc");
        if(first) {
            char receipt[NAND_SESSION_PATH + 16];
            snprintf(receipt, sizeof receipt, "%s/%s.verified", folder, name);
            if(storage_common_stat(zf->storage, receipt, NULL) != FSE_OK) continue;
        }
        ++count;
        if(count == 1 || first) {
            memcpy(path, folder, base);
            path[base] = '/';
            strcpy(path + base + 1, name);
            original = first;
        }
    }
    if(ok) {
        FS_Error status = storage_file_get_error(dir);
        ok = storage_dir_close(dir) && (status == FSE_OK || status == FSE_NOT_EXIST);
    }
    if(dir) storage_file_free(dir);
    if(!ok) {
        nand_notice(zf->dialogs, "Cannot open folder", "Check the SD card.");
        return false;
    }
    const char* error = count ? zf_file_open(zf->storage, path, &preview) : "No saved images";
    char body[104], builds[14];
    if(error)
        snprintf(body, sizeof(body), "%u files\n%s", count, error);
    else {
        const ZfProbe* p = &preview.probe;
        zf_kernel_label(p, builds);
        snprintf(
            body,
            sizeof(body),
            "%.11s %u MiB\nKernel %s\n%u files  %s",
            p->have_smc ? p->smc.family_name : "Unknown",
            (unsigned)(p->image.data_bytes >> 20),
            builds,
            count,
            original ? "Original" : "First file");
    }
    for(;;) {
        char alias[ZfStemMax + 1], title[20];
        if(zf_folder_name(zf->storage, folder, alias, false))
            snprintf(title, sizeof(title), "%.16s", alias);
        else
            snprintf(title, sizeof(title), "Xbox %.8s", folder + strlen(folder) - 8);
        DialogMessageButton button = zf_choice(zf, title, body, "Name", "Files", "History");
        if(button == DialogMessageButtonCenter) return true;
        if(button == DialogMessageButtonLeft) {
            if(count)
                zf_name_console(zf, path);
            else
                nand_notice(zf->dialogs, "Empty folder", "Save a backup first.");
        } else if(button == DialogMessageButtonRight) {
            ZfHistory h;
            char detail[144];
            if(!error) {
                snprintf(
                    detail,
                    sizeof(detail),
                    "%s\n%s",
                    strrchr(path, '/') + 1,
                    preview.action == ZfRestore ? "Has backup receipt\nVerify to check hash" :
                    preview.invalid_receipt     ? "Invalid receipt" :
                                                  "No backup receipt");
                nand_notice(zf->dialogs, "Sampled image", detail);
            }
            if(zf_history(zf->storage, folder, &h, NULL))
                snprintf(detail, sizeof(detail), "%s\n%s\n%s", h.rows[0], h.rows[1], h.rows[2]);
            else
                strcpy(detail, "No saved history.");
            nand_notice(zf->dialogs, "Recent activity", detail);
        } else
            return false;
    }
}

ZF_UI_CODE static void zf_card_test(ZfApp* zf) {
    DialogMessageButton choice = zf_choice(
        zf,
        "Test microSD",
        "Read 1 MiB of a file\nor write and check\na temporary file.",
        "Back",
        "Read",
        "Both");
    char path[NAND_SESSION_PATH];
    bool read = choice == DialogMessageButtonCenter;
    if(read) {
        char directory[NAND_SESSION_PATH] = ZF_ROOT;
        unsigned offset = 0, selected = 0;
        bool library = true;
        if(!zf_pick_image(zf, directory, &offset, &selected, &library, path)) return;
    } else if(choice != DialogMessageButtonRight)
        return;
    zf->sector = 512;
    ZfBench result;
    const char* error = zf_bench_sd(zf->storage, read ? path : NULL, &result, zf_progress, zf);
    if(error)
        nand_notice(zf->dialogs, "Test stopped", error);
    else {
        char text[96];
        if(read)
            snprintf(
                text,
                sizeof(text),
                "Read %lu KiB/s\n%lu byte chunks",
                (unsigned long)result.read_kib,
                (unsigned long)result.chunk_bytes);
        else
            snprintf(
                text,
                sizeof(text),
                "Read %lu KiB/s\nWrite %lu KiB/s\nReadback passed",
                (unsigned long)result.read_kib,
                (unsigned long)result.write_kib);
        zf_finished(zf, "SD test", NULL);
        nand_notice(zf->dialogs, "SD speed", text);
    }
}

typedef struct {
    NandBus* bus;
    uint32_t pages, warnings, last;
} HealthReader;

/* Only the diagnostic uses the raw recovery path on marked NAND pages.
 * Keep the normal backup, identity and comparison paths strict. */
static bool zf_health_read(void* ctx, uint32_t offset, void* out, size_t size) {
    HealthReader* reader = ctx;
    if(reader->bus->emmc) return zf_live_read(reader->bus, offset, out, size);
    uint32_t page = offset / 528;
    if(size != 528 || offset % 528 || page >= reader->pages ||
       zf_bus_command(reader->bus, 0x02, page, out))
        return false;
    if((reader->bus->status & 0x7c) && reader->last != page) {
        reader->last = page;
        ++reader->warnings;
    }
    return true;
}

ZF_UI_CODE static void zf_health(ZfApp* zf, ZfFile* file) {
    char text[100];
    ZfMap current;
    uint32_t warnings = 0;
    const char* error;
    if(!file) {
        NandBus bus = {0};
        NandGeometry geometry = {0};
        if(!zf_open(zf, &bus, &geometry)) return;
        HealthReader reader = {.bus = &bus, .pages = geometry.pages, .last = UINT32_MAX};
        error = zf_live_health(
            zf_health_read,
            &reader,
            geometry.pages,
            bus.emmc ? 3 : geometry.spare_layout,
            &current,
            zf_progress,
            zf);
        warnings = reader.warnings;
        nand_bus_close(&bus);
    } else {
        zf->sector = file->probe.image.format == NandImageRaw ? 528 : 512;
        error = zf_map(zf->storage, file, NULL, &current, zf_progress, zf);
    }
    if(error) {
        nand_notice(zf->dialogs, "Check stopped", error);
        return;
    }
    if(current.logical) {
        if(zf->sector == 528)
            snprintf(
                text,
                sizeof(text),
                "Layout unknown\nECC pages %lu\nNo marker counts",
                (unsigned long)current.ecc_pages);
        else
            strcpy(text, "Data only\nNo spare or ECC\ncounts available.");
    } else {
        snprintf(
            text,
            sizeof(text),
            "Bad blocks %u\nECC pages %lu\nLikely remaps %u",
            current.bad,
            (unsigned long)current.ecc_pages,
            current.remaps);
    }
    zf_finished(zf, "Health", file ? file->path : NULL);
    if(warnings) {
        char warning[80];
        snprintf(
            warning,
            sizeof(warning),
            "Controller flags on\n%lu pages.\nCheck raw results.",
            (unsigned long)warnings);
        nand_notice(zf->dialogs, "NAND warnings", warning);
    }
    if(!file && current.unstable) {
        LinkStatus last = zf->links[zf_transport_profile()];
        zf->retry_ceiling = last.khz * 1000u;
        zf->retry_config = last.config;
        zf_transport_invalidate();
        zf->recognized[0] = 0;
        char warning[76];
        snprintf(
            warning,
            sizeof(warning),
            "%lu pages differ\nCheck link speed.\nRepeat before use.",
            (unsigned long)current.unstable);
        nand_notice(zf->dialogs, "Unstable reads", warning);
    }
    bool compare = file && current.identified && !current.logical;
    DialogMessageButton choice = zf_choice(
        zf, "Flash health", text, "Done", NULL, file ? (compare ? "Trend" : NULL) : "Reads");
    if(!file && choice == DialogMessageButtonRight) {
        if(current.unstable)
            snprintf(
                text,
                sizeof(text),
                "%lu pages differ\nFirst page %lu\nCheck link speed",
                (unsigned long)current.unstable,
                (unsigned long)current.first_unstable);
        else
            strcpy(text, "Two reads agreed\non every page.");
        nand_notice(zf->dialogs, "Read stability", text);
    } else if(compare && choice == DialogMessageButtonRight) {
        char directory[NAND_SESSION_PATH], other[NAND_SESSION_PATH];
        strcpy(directory, file->path);
        *strrchr(directory, '/') = 0;
        bool library = !strcmp(directory, ZF_ROOT);
        unsigned offset = 0, selected = 0;
        zf->picking_second = true;
        bool picked = zf_pick_image(zf, directory, &offset, &selected, &library, other);
        zf->picking_second = false;
        if(picked) {
            ZfMap old = {0};
            /* This path leaves the picker after the report. Reuse its closed
             * preview while keeping only the two compact maps. */
            uint64_t size = file->probe.image.file_bytes;
            error = !strcmp(other, file->path) ? "Choose older file." :
                                                 zf_file_open(zf->storage, other, file);
            if(!error && file->probe.image.file_bytes != size) error = "Different sizes.";
            if(!error) error = zf_map(zf->storage, file, NULL, &old, zf_progress, zf);
            if(!error && (!old.identified || old.logical || old.layout != current.layout ||
                          memcmp(old.fingerprint, current.fingerprint, 32)))
                error = "Console or layout\nnot matched.";
            if(!error) {
                unsigned added = 0;
                for(unsigned i = 0; i < current.blocks; ++i)
                    if((current.flags[i] & ZfBad) && !(old.flags[i] & ZfBad)) ++added;
                snprintf(
                    text,
                    sizeof(text),
                    "New bad blocks %u\nECC pages %+ld\nRemaps %+d",
                    added,
                    (long)current.ecc_pages - (long)old.ecc_pages,
                    (int)current.remaps - (int)old.remaps);
            }
            nand_notice(
                zf->dialogs,
                error ? "Trend unavailable" : "Since older file",
                error ? error : text);
            free(old.flags);
            file->path = NULL;
        }
    }
    free(current.flags);
}

static bool zf_audit_issue(void* ctx, const char* name, const char* reason, const char* same) {
    ZfApp* zf = ctx;
    if(zf->quiet) return true;
    char text[80];
    if(same)
        snprintf(text, sizeof(text), "%s\nMatches\n%s", name, same);
    else
        snprintf(text, sizeof(text), "%s", name);
    DialogMessageButton b = zf_choice(zf, reason, text, "Stop", "Quiet", "Next");
    zf->quiet = b == DialogMessageButtonCenter;
    return zf->quiet || b == DialogMessageButtonRight;
}

ZF_UI_CODE static void zf_review_library(ZfApp* zf) {
    if(zf_choice(
           zf,
           "Audit backups?",
           "Scan app data and\nconsole folders.\nNo changes to files.",
           "Back",
           NULL,
           "Audit") != DialogMessageButtonRight)
        return;
    ZfAudit totals;
    zf->quiet = false;
    const char* error = zf_audit(zf->storage, &preview, &totals, zf_progress, zf_audit_issue, zf);
    char report[100];
    snprintf(
        report,
        sizeof(report),
        "%u/%u hash OK\nMissing receipt %u\nErrors %u   Dupes %u",
        totals.matched,
        totals.files,
        totals.missing,
        totals.damaged,
        totals.duplicates);
    nand_notice(zf->dialogs, error ? "Audit stopped" : "Backup audit", error ? error : report);
    if(totals.limited) nand_notice(zf->dialogs, "Low memory", "Duplicate check\nwas incomplete.");
}

ZF_UI_CODE static void zf_browse(ZfApp* zf) {
    char directory[NAND_SESSION_PATH] = ZF_ROOT, path[NAND_SESSION_PATH];
    unsigned offset = 0, selected = 0;
    bool consoles = zf->action == ZfActionLibrary;
    if(!consoles && zf->recognized[0] && storage_dir_exists(zf->storage, zf->recognized))
        strcpy(directory, zf->recognized);
    else if(
        !consoles && zf->prefs.remember && zf->prefs.directory[0] &&
        storage_dir_exists(zf->storage, zf->prefs.directory))
        strcpy(directory, zf->prefs.directory);
    if(!storage_dir_exists(zf->storage, directory)) {
        if(consoles) {
            nand_notice(zf->dialogs, "No library", "Check the SD card.");
            return;
        }
        strcpy(directory, "/ext");
    }
    bool library = !strcmp(directory, ZF_ROOT);
    while(zf_pick_image(zf, directory, &offset, &selected, &library, path)) {
        zf->cancelled = false;
        zf->completed = (ZfMeter){0};
        if(consoles && library) {
            if(zf_console_card(zf, path)) {
                strcpy(directory, path);
                library = false;
                offset = selected = 0;
            }
            continue;
        }
        if(zf->prefs.remember && strcmp(zf->prefs.directory, directory)) {
            memset(zf->prefs.directory, 0, sizeof(zf->prefs.directory));
            strcpy(zf->prefs.directory, directory);
            zf_save_settings(zf);
        }
        if(zf->action == ZfActionVerify || zf->action == ZfActionHealth) {
            const char* error = zf_file_open(zf->storage, path, &preview);
            if(error)
                nand_notice(zf->dialogs, "Cannot open", error);
            else if(zf->action == ZfActionHealth)
                zf_health(zf, &preview);
            else if(preview.action == ZfInspect)
                nand_notice(zf->dialogs, "Check size", "Choose a full dump.");
            else if(
                zf_choice(
                    zf,
                    "Compare to Xbox?",
                    "Read only\nXbox in standby\nCheck wiring first",
                    "Cancel",
                    NULL,
                    "Compare") == DialogMessageButtonRight)
                zf_compare(zf, path);
            break;
        }
        if(zf->action == ZfActionDiff) {
            const char* error = zf_file_open(zf->storage, path, &preview);
            if(error)
                nand_notice(zf->dialogs, "First image", error);
            else
                zf_inspect_map(zf, &preview, true);
            break;
        }
        zf_show_image(zf, path, false);
        if(zf->cancelled) break;
    }
}

ZF_UI_CODE static void zf_usb_recover(ZfApp* zf) {
    char newest[64];
    FuriString* path =
        furi_string_alloc_set_str(zf_host_latest_undo(zf->storage, newest) ? newest : ZF_ROOT);
    DialogsFileBrowserOptions options;
    dialog_file_browser_set_basic_options(&options, ".undo", NULL);
    options.base_path = ZF_ROOT;
    options.hide_ext = false;
    if(dialog_file_browser_show(zf->dialogs, path, path, &options) &&
       zf_choice(
           zf,
           "Undo PC writes?",
           "Same Xbox in standby\nNewest .undo first\nRewrites the console",
           "Cancel",
           NULL,
           "Undo") == DialogMessageButtonRight &&
       zf_preflight(zf, true, 8704, 0) && zf_prepare_link(zf)) {
        ZfHost* host = zf_host_alloc(zf->storage, zf->keys, true);
        zf_progress(zf, "Check and undo writes", 0, 0);
        bool ok = !zf->cancelled && zf_host_recover(host, furi_string_get_cstr(path));
        const char* error = zf_host_error(host);
        char reason[120];
        snprintf(
            reason,
            sizeof reason,
            "%s",
            error ? error : "May be incomplete.\nLeave the Xbox off.\nKeep undo and state files.");
        zf_host_free(host);
        if(ok) zf_finished(zf, "Undo verified", NULL);
        nand_notice(
            zf->dialogs,
            ok ? "Undo verified" : "Undo stopped",
            ok ? "This log restored.\nKeep undo and state\nfiles together." : reason);
    }
    furi_string_free(path);
}

/* The idle session screen is replaced when data starts flowing. */
static void zf_session_screen(ZfApp* zf, const char* stage, const char* hint) {
    furi_mutex_acquire(zf->mutex, FuriWaitForever);
    zf->stage = stage;
    zf->hint = hint;
    zf->show_progress = false;
    furi_mutex_release(zf->mutex);
    view_port_update(zf->viewport);
}

static bool zf_pc_session(ZfApp* zf, bool writable) {
    if(!zf_preflight(zf, writable, 8704, 0) || !zf_progress(zf, "Starting USB", 0, 0))
        return false;
    if(zf_transport_profile() == ZfTransportSafe || !zf_transport_ready()) {
        nand_notice(zf->dialogs, "Link changed", "Check the wiring.\nRestart the job.");
        return false;
    }
    zf_session_screen(
        zf,
        writable ? "PC writes enabled" : "Read only via USB",
        writable ? "Verify after writing" : "Read twice on PC");
    if(writable && !zf_pc_marker(zf->storage, zf->backup_name, true)) {
        nand_notice(
            zf->dialogs,
            "PC writes blocked",
            "Check SD space and\nSettings > Recovery\n> Check PC write.");
        return false;
    }
    zf->completed = (ZfMeter){0};
    const char* report = zf_usb_run(zf->storage, zf->keys, writable);
    if(report) nand_notice(zf->dialogs, "PC session ended", report);
    if(writable) {
        unsigned long pages = zf_usb_verified_writes();
        const char* undo = zf_usb_undo_path();
        if(*undo || pages) {
            char text[112];
            const char* name = strrchr(undo, '/');
            snprintf(
                text,
                sizeof(text),
                "%lu writes verified\n%s\n%s",
                pages,
                name ? name + 1 : "Keep undo files",
                report ? "Check recovery" : "Compare full image");
            nand_notice(zf->dialogs, report ? "Write uncertain" : "Page checks only", text);
            if(!report && pages) {
                zf_finished(zf, "Page checks", NULL);
                zf_notify(zf);
            }
        }
        /* A host may close a port after a partial set of commands. Never
         * claim whole-image verification or remove any recovery journal. */
        if((!report || (!pages && !*undo)) &&
           storage_common_remove(zf->storage, ZF_PC_PENDING) != FSE_OK)
            nand_notice(zf->dialogs, "Reminder kept", "Review PC write\nin Recovery.");
    } else if(!report && zf->completed.total) {
        zf_finished(zf, "PC read sent", NULL);
    }
    /* A broken stream has already ended with its original error status. */
    if(!writable && !zf_transport_ready() && !zf->cancelled && zf_slower(zf))
        nand_notice(zf->dialogs, "Lower speed tested", "Restart the read\nin J-Runner.");
    return true;
}

static bool zf_workflow_step(void* context, ZfWorkflowStep step) {
    ZfApp* zf = context;
    switch(step) {
    case ZfWorkflowReadSession:
        return zf_pc_session(zf, false);
    case ZfWorkflowBackup:
        return zf_backup(zf, false);
    case ZfWorkflowConsent: {
        if(!zf_progress(zf, "SD backup verified", 1, 1)) return false;
        char text[96];
        snprintf(
            text, sizeof(text), "SD backup verified\n%s\nExperimental writes", zf->backup_name);
        return zf_choice(zf, "Allow PC writes?", text, "Cancel", NULL, "Enable") ==
               DialogMessageButtonRight;
    }
    case ZfWorkflowWriteSession:
        return zf_pc_session(zf, true);
    default:
        return false;
    }
}

ZF_UI_CODE static void zf_quick_help(ZfApp* zf) {
    static const struct {
        const char* title;
        const char* body;
    } pages[] = {
        {"Controls", "Up/Down to move\nOK to choose\nBack to return or cancel"},
        {"Wiring", "Power off to wire.\nKeep Xbox in standby.\nRetest if wiring changes."},
        {"Back up", "Read > Console to SD\nTwo reads must match.\nKeep the .verified file."},
        {"Resume a read", "Same Xbox and SD\nRead > Console to SD\nResume checks data"},
        {"Saved images", "Console info >\nOpen SD image\nOK > Verify SD image"},
        {"My consoles", "Console info >\nMy consoles\nName, files, history"},
        {"Diagnostics", "Settings > Diagnostics\nTest SD, USB or wiring\nView last transfer"},
        {"Block map", "OK on an SD image\nLeft/Right to move\nUp/Down to jump"},
        {"Write", "Use the same Xbox.\nBackup runs first.\nConfirm to allow writes."},
        {"SD writes", "Skip equal blocks\nVerify all bytes\nNo automatic retry"},
        {"PC page checks", "Verify > Console vs SD\nChoose the intended\nimage before booting."},
        {"PC to SD", "Pick a size template.\nFull Write NAND only.\nWait for SD check."},
        {"Interrupted write", "Keep the Xbox off.\nSettings > Recovery\nKeep all .undo files."},
    };
    unsigned page = 0;
    for(;;) {
        char title[32];
        snprintf(
            title,
            sizeof(title),
            "%u/%u  %s",
            page + 1,
            (unsigned)COUNT_OF(pages),
            pages[page].title);
        bool next = page + 1 < COUNT_OF(pages);
        DialogMessageButton button = zf_choice(
            zf, title, pages[page].body, page ? "Prev" : NULL, "Done", next ? "Next" : NULL);
        if(button == DialogMessageButtonRight && next)
            ++page;
        else if(button == DialogMessageButtonLeft && page)
            --page;
        else
            break;
    }
}

ZF_UI_CODE static void zf_dispatch(ZfApp* zf, ZfMenuAction action) {
    switch(action) {
    case ZfActionJrunnerRead:
        if(zf_prepare_link(zf)) zf_workflow_run(zf, ZfSetupRead, zf_workflow_step);
        break;
    case ZfActionJrunnerWrite:
        if(storage_common_stat(zf->storage, ZF_PC_PENDING, NULL) != FSE_NOT_EXIST) {
            zf_pc_review(zf);
            break;
        }
        if(!zf_preflight(zf, true, 8704, 0)) break;
        /* zf_backup prepares the same link used for USB, before any consent. */
        zf_workflow_run(zf, ZfSetupWrite, zf_workflow_step);
        break;
    case ZfActionCard:
        zf_card_test(zf);
        break;
    case ZfActionUsbBench:
        if(zf_choice(
               zf,
               "USB speed test",
               "Choose an SD image.\nIn J-Runner, select\nRead NAND.",
               "Cancel",
               NULL,
               "Choose") == DialogMessageButtonRight)
            zf_browse(zf);
        break;
    case ZfActionWiring: {
        nand_notice(
            zf->dialogs, "Wiring guide", "Power off to wire.\nNo power pins.\nCount from pad 1.");
        InputKey key;
        furi_mutex_acquire(zf->mutex, FuriWaitForever);
        zf->gpio_map = zf_transport_profile() == ZfTransportSafe ?
                           zf->prefs.gpio :
                           zf_transport_profile() == ZfTransportFastGpio;
        zf->wiring = true;
        for(;;) {
            furi_mutex_release(zf->mutex);
            view_port_update(zf->viewport);
            bool ok = furi_message_queue_get(zf->keys, &key, FuriWaitForever) == FuriStatusOk;
            furi_mutex_acquire(zf->mutex, FuriWaitForever);
            if(!ok || key == InputKeyBack) break;
            if(key == InputKeyUp) zf->wire = (zf->wire + 6) % 7;
            if(key == InputKeyDown) zf->wire = (zf->wire + 1) % 7;
            if(key == InputKeyOk) zf->board = (zf->board + 1) % 3;
            if(key == InputKeyLeft || key == InputKeyRight) zf->gpio_map = !zf->gpio_map;
        }
        zf->wiring = false;
        furi_mutex_release(zf->mutex);
        break;
    }
    case ZfActionAudit:
        zf_review_library(zf);
        break;
    case ZfActionHealth: {
        DialogMessageButton b = zf_choice(
            zf,
            "Flash health",
            "SD compares backups.\nLive reads twice.\nXbox in standby.",
            "Back",
            "SD",
            "Live");
        if(b == DialogMessageButtonCenter) zf_browse(zf);
        if(b == DialogMessageButtonRight) zf_health(zf, NULL);
        break;
    }
    case ZfActionCapture: {
        FileDialog dialog = {0};
        Submenu* menu = submenu_alloc();
        submenu_set_header(menu, "New image: target flash");
        for(unsigned i = 0; i < ZfCaptureTargetCount; ++i)
            submenu_add_item(menu, zf_capture_target(i)->name, i + 1, zf_select, &dialog);
        zf_modal(zf, &dialog, submenu_get_view(menu));
        submenu_free(menu);
        const ZfCaptureTarget* target = dialog.choice ? zf_capture_target(dialog.choice - 1) :
                                                        NULL;
        if(target) {
            uint32_t sector = (target->config >> 28) == 0xc ? 512u : 528u;
            char text[96];
            snprintf(
                text,
                sizeof text,
                "%s\n%lu raw KiB\nPC image must match",
                target->name,
                (unsigned long)(target->mib * 2048u * sector / 1024u));
            if(zf_choice(zf, "Capture this size?", text, "Back", NULL, "Start") ==
               DialogMessageButtonRight)
                zf_capture_image(zf, target);
        }
        break;
    }
    case ZfActionVerify:
    case ZfActionLibrary:
    case ZfActionDiff:
    case ZfActionOpen:
    case ZfActionSdWrite:
    case ZfActionSdExport:
        zf_browse(zf);
        break;
    case ZfActionReview:
        nand_write_review_action(zf->storage, zf->dialogs, zf_review_progress, zf);
        break;
    case ZfActionPcReview:
        zf_pc_review(zf);
        break;
    case ZfActionUsbRecover:
        zf_usb_recover(zf);
        break;
    case ZfActionGpio:
    case ZfActionSpi:
        if(!zf_transport_resume(action == ZfActionSpi ? ZfTransportSpi1 : ZfTransportFastGpio))
            nand_notice(zf->dialogs, "Pins in use", "End the session\nand try again.");
        else {
            zf->recognized[0] = 0;
            zf_prefer(zf, action == ZfActionGpio);
        }
        break;
    case ZfActionLast:
        zf_last(zf);
        break;
    case ZfActionPreferences:
        zf_settings(zf);
        break;
    case ZfActionRam: {
        char text[80];
        zf_bench_ram(text);
        nand_notice(zf->dialogs, "Memory", text);
        break;
    }
    case ZfActionLinkTest:
    case ZfActionRetest:
        zf_qualify(zf, true);
        break;
    case ZfActionDetect:
    case ZfActionBackup: {
        bool save = action == ZfActionBackup;
        char text[76];
        snprintf(
            text,
            sizeof(text),
            "Xbox in standby\n%s\n%s",
            zf->transport,
            save ? "Read twice, verify" : "Read flash details");
        if(zf_choice(
               zf,
               save ? "Back up to SD?" : "Check console?",
               text,
               "Cancel",
               NULL,
               save ? "Back up" : "Detect") == DialogMessageButtonRight) {
            if(save)
                zf_backup(zf, true);
            else
                zf_detect(zf);
        }
        break;
    }
    case ZfActionUartKernel:
    case ZfActionUartSmc:
    case ZfActionUartBoth: {
        bool dual = action == ZfActionUartBoth;
        const char* wiring = dual ? "Unplug SPI and SMBus\nUse pins 13 to 16\nUSB 1 + USB 2" :
                                    "Use pins 13 and 14\nOpen USB port 2\n115200 8N1";
        if(zf_choice(zf, zf->stage, wiring, "Cancel", NULL, "Start") == DialogMessageButtonRight) {
            zf_session_screen(zf, dual ? "Kernel 1     SMC 2" : "Open USB port 2", "115200 8N1");
            const char* error = zf_uart_run(zf->keys, dual);
            if(error) nand_notice(zf->dialogs, "UART unavailable", error);
        }
        break;
    }
    case ZfActionGuide:
        zf_quick_help(zf);
        break;
    case ZfActionAbout: {
        InputKey key;
        while(furi_message_queue_get(zf->keys, &key, FuriWaitForever) == FuriStatusOk) {
            if(key == InputKeyBack || key == InputKeyOk || key == InputKeyLeft) break;
        }
        break;
    }
    default:
        break;
    }
}

int32_t zeroflasher360_app(void* context) {
    static ZfApp zf;
    zf = (ZfApp){.action = ZfActionOpen};
    bool direct = context && *(const char*)context;
    zf_transport_label(&zf);
    zf_usb_observe(zf_transfer, &zf);
    zf.storage = furi_record_open(RECORD_STORAGE);
    storage_simply_mkdir(zf.storage, "/ext/apps_data");
    storage_simply_mkdir(zf.storage, ZF_ROOT);
    zf_preferences(zf.storage, &zf.prefs, false);
    zf.dialogs = furi_record_open(RECORD_DIALOGS);
    zf.gui = furi_record_open(RECORD_GUI);
    zf.keys = furi_message_queue_alloc(8, sizeof(InputKey));
    zf.mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    zf.viewport = view_port_alloc();
    view_port_draw_callback_set(zf.viewport, zf_draw, &zf);
    view_port_input_callback_set(zf.viewport, zf_input, &zf);
    gui_add_view_port(zf.gui, zf.viewport, GuiLayerFullscreen);
    if(zf_legacy_write_status(zf.storage) == FSE_OK)
        nand_notice(zf.dialogs, "Old write pending", legacy_warning);
    if(storage_common_stat(zf.storage, NAND_WRITE_PENDING, NULL) == FSE_OK &&
       zf_choice(
           &zf,
           "SD write pending",
           "Keep the Xbox off.\nCheck the SD backup?\nNo automatic resume.",
           "Later",
           NULL,
           "Review") == DialogMessageButtonRight) {
        furi_mutex_acquire(zf.mutex, FuriWaitForever);
        zf.action = ZfActionReview;
        zf.stage = "Check SD write";
        zf.running = true;
        furi_mutex_release(zf.mutex);
        zf_dispatch(&zf, ZfActionReview);
        furi_mutex_acquire(zf.mutex, FuriWaitForever);
        zf.running = false;
        zf.cancelled = false;
        zf.show_progress = false;
        furi_mutex_release(zf.mutex);
        view_port_update(zf.viewport);
    }
    if(storage_common_stat(zf.storage, ZF_PC_PENDING, NULL) == FSE_OK &&
       zf_choice(
           &zf,
           "Check PC write",
           "USB session stopped\nbefore clean exit.\nReview backup info?",
           "Later",
           NULL,
           "Review") == DialogMessageButtonRight)
        zf_pc_review(&zf);
    if(direct) {
        furi_mutex_acquire(zf.mutex, FuriWaitForever);
        zf.action = ZfActionOpen;
        zf.running = true;
        zf.stage = "Opening SD image";
        furi_mutex_release(zf.mutex);
        zf_show_image(&zf, context, false);
        goto cleanup;
    }
    zf_read_hint(&zf);

    InputKey key;
    while(furi_message_queue_get(zf.keys, &key, FuriWaitForever) == FuriStatusOk) {
        furi_mutex_acquire(zf.mutex, FuriWaitForever);
        if(key == InputKeyBack || (key == InputKeyLeft && zf.menu.page != ZfMenuHome)) {
            bool parent = zf_menu_back(&zf.menu);
            furi_mutex_release(zf.mutex);
            if(!parent) break;
            view_port_update(zf.viewport);
            continue;
        }
        if(key == InputKeyUp) zf_menu_move(&zf.menu, true);
        if(key == InputKeyDown) zf_menu_move(&zf.menu, false);
        ZfMenuAction selected = ZfActionNone;
        if(key == InputKeyOk ||
           (key == InputKeyRight && zf_menu_current(&zf.menu)->action == ZfActionNone)) {
            zf.stage = zf_menu_current(&zf.menu)->label;
            selected = zf_menu_choose(&zf.menu);
        }
        zf.action = selected;
        zf.running = selected != ZfActionNone;
        zf.percent = 0;
        zf.completed = (ZfMeter){0};
        zf.forecast = (ZfForecast){0};
        zf.sd_timing = (ZfImageTiming){0};
        zf.hint = NULL;
        zf.show_progress = false;
        furi_mutex_release(zf.mutex);
        view_port_update(zf.viewport);
        if(selected == ZfActionNone) continue;

        zf.cancelled = false;
        zf_dispatch(&zf, selected);
        while(furi_message_queue_get(zf.keys, &key, 0) == FuriStatusOk) {
        }
        furi_mutex_acquire(zf.mutex, FuriWaitForever);
        zf.running = false;
        zf_transport_label(&zf);
        furi_mutex_release(zf.mutex);
        view_port_update(zf.viewport);
    }
cleanup:
    zf_usb_observe(NULL, NULL);
    gui_remove_view_port(zf.gui, zf.viewport);
    view_port_free(zf.viewport);
    furi_mutex_free(zf.mutex);
    furi_message_queue_free(zf.keys);
    furi_record_close(RECORD_GUI);
    furi_record_close(RECORD_DIALOGS);
    furi_record_close(RECORD_STORAGE);
    return 0;
}
