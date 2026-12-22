#include "interface.h"

#include "../uhf_scan_file.h"
#include "../uhf_scan_radio.h"

#include <furi.h>
#include <furi_hal.h>
#include <gui/canvas.h>
#include <input/input.h>
#include <notification/notification.h>
#include <notification/notification_messages.h>
#include <storage/storage.h>
#include <toolbox/api_lock.h>
#include <flipper_application/flipper_application.h>
#include <stdio.h>
#include <string.h>

#define SCAN_DIR          "/ext/apps_data/seader/uhf_scans"
#define SCAN_CURRENT      "/ext/apps_data/seader/uhf_scan_current"
// Flush with half the table free: sightings still arrive while the inventory stops.
#define SCAN_HIGH_WATER   64U
#define SCAN_STACK_BYTES  3072U
#define SCAN_RECENT       8U
#define SCAN_LINK_LOST    32U
#define SCAN_SILENT_LOST  4U
// Board power is cut, but a USB cable keeps feeding the module: on the bench it still
// answers with the enable pin low. So the text asks for the cable to be pulled.
#define SCAN_RF_MAY_BE_ON "RF may be on: unplug USB"

#ifdef SEADER_ENABLE_RESOURCE_TRANSITION_LOG
static void scan_trace_heap(const char* stage) {
    FURI_LOG_I(
        "SeaderScan",
        "%s heap=%lu stack=%lu",
        stage,
        (unsigned long)memmgr_get_free_heap(),
        (unsigned long)furi_thread_get_stack_space(furi_thread_get_current_id()));
}
#else
#define scan_trace_heap(stage) ((void)0)
#endif

typedef enum {
    ScanUiStarting,
    ScanUiLive,
    ScanUiProcessing,
    ScanUiList,
    ScanUiMenu,
    ScanUiHunt,
    ScanUiTid,
    ScanUiWarning,
    ScanUiRecovery,
} ScanUiState;

typedef enum {
    ScanActionNone,
    ScanActionStop,
    ScanActionUp,
    ScanActionDown,
    ScanActionLeft,
    ScanActionRight,
    ScanActionOk,
    ScanActionBack,
} ScanAction;

typedef struct {
    ScanUiState state;
    uint64_t reads;
    uint64_t reads_at_risk;
    uint32_t unique;
    uint32_t row;
    uint32_t rows;
    uint32_t count;
    uint8_t epc[SEADER_UHF_SCAN_EPC_MAX];
    uint8_t epc_len;
    uint8_t tid[32];
    uint8_t tid_len;
    uint8_t recent[3][4];
    uint8_t recent_len[3];
    int8_t recent_rssi[3];
    uint8_t pick_row;
    uint8_t fill;
    uint16_t permille;
    uint16_t seconds;
    uint32_t lost;
    bool pick;
    bool tid_failed;
    int8_t rssi;
    bool show_tid;
    bool unique_estimated;
    bool incomplete;
    bool saved;
    bool recovery_corrupt;
    bool error;
    uint8_t menu;
    char message[30];
} ScanModel;

typedef struct {
    View* view;
    FuriThread* thread;
    FuriMessageQueue* actions;
    SeaderUhfScanExitCallback exit_callback;
    SeaderUhfScanExitCallback rf_fault_callback;
    void* exit_context;
    SeaderUhfSettings ordinary;
    SeaderUhfSettings scan_settings;
    Storage* storage;
    NotificationApp* notifications;
    SeaderUhfScanTable* table;
    SeaderUhfScanFile* file;
    SeaderUhfScanRadio* radio;
    uint32_t row;
    uint32_t rows;
    uint32_t recent_new;
    uint32_t recent_total;
    uint8_t recent_epc[SCAN_RECENT][SEADER_UHF_SCAN_EPC_MAX];
    uint8_t recent_epc_len[SCAN_RECENT];
    int8_t recent_rssi[SCAN_RECENT];
    uint8_t recent_count;
    uint8_t pick_cursor;
    volatile bool pick;
    uint32_t dropped;
    uint32_t invalid_base;
    uint32_t progress_begin;
    bool tag_limit;
    bool tid_failed;
    uint32_t last_beep;
    uint32_t last_redraw;
    int16_t hunt_rssi;
    uint8_t menu;
    bool show_tid;
    bool tid_valid;
    uint32_t tid_row;
    uint8_t tid[32];
    uint8_t tid_len;
    volatile bool stop_requested;
    bool incomplete;
    bool failed;
    bool started;
    bool saved;
    bool recovered;
    bool recovery_corrupt;
    bool rf_active;
    bool radio_ready;
    bool radio_restore_failed;
    bool rf_off_unconfirmed;
    volatile bool shutting_down;
    volatile bool finalizing;
    volatile bool cancel_processing;
    bool processing_paused;
    bool limit_reached;
    uint64_t lost_reads;
    uint8_t hunt_epc[SEADER_UHF_SCAN_EPC_MAX];
    uint8_t hunt_epc_len;
    char base_path[96];
    char error[40];
} Scan;

static const NotificationSequence scan_found =
    {&message_note_c5, &message_delay_25, &message_sound_off, NULL};
static const NotificationSequence scan_hunt_near =
    {&message_note_g5, &message_delay_25, &message_sound_off, NULL};
static const NotificationSequence scan_hunt_far =
    {&message_note_c4, &message_delay_25, &message_sound_off, NULL};

static void scan_model_state(Scan* scan, ScanUiState state, const char* message) {
    uint64_t reads_at_risk = 0;
    if(scan->failed && scan->table) {
        SeaderUhfScanRecord record;
        for(size_t i = 0; i < scan->table->used; i++) {
            if(seader_uhf_scan_recent(scan->table, i, &record)) reads_at_risk += record.count;
        }
    }
    with_view_model(
        scan->view,
        ScanModel * model,
        {
            model->state = state;
            model->incomplete = scan->incomplete;
            model->recovery_corrupt = scan->recovery_corrupt;
            model->error = scan->failed;
            model->reads_at_risk = reads_at_risk;
            if(message) snprintf(model->message, sizeof(model->message), "%s", message);
        },
        true);
}

static void scan_set_error(Scan* scan, const char* message) {
    scan->failed = true;
    if(scan->table && scan->table->reads) scan->incomplete = true;
    snprintf(scan->error, sizeof(scan->error), "%s", message);
    scan_model_state(scan, ScanUiWarning, message);
}

static void scan_format_hex(char* out, size_t cap, const uint8_t* bytes, size_t length) {
    static const char hex[] = "0123456789ABCDEF";
    if(!cap) return;
    size_t max_bytes = (cap - 1U) / 2U;
    if(length > max_bytes) length = max_bytes;
    for(size_t i = 0; i < length; i++) {
        out[i * 2U] = hex[bytes[i] >> 4U];
        out[i * 2U + 1U] = hex[bytes[i] & 15U];
    }
    out[length * 2U] = '\0';
}

// Eight bytes to a line, each line continuing where the last one stopped. A value of up
// to 16 bytes keeps the roomy two-line layout; a longer one takes four tighter lines.
static void scan_draw_value(Canvas* canvas, const uint8_t* bytes, size_t length, bool tid) {
    char value[17];
    bool tight = length > 16U;
    uint8_t y = tight ? (tid ? 28U : 20U) : (tid ? 43U : 27U);
    for(size_t offset = 0; offset < length && offset < 32U; offset += 8U) {
        scan_format_hex(value, sizeof(value), bytes + offset, length - offset);
        canvas_draw_str(canvas, 2, y, value);
        y += tight ? 8U : (tid ? 11U : 12U);
    }
}

// Flipper's malloc halts the device when the heap is exhausted, so ask before taking.
static void* scan_try_alloc(size_t size) {
    void* memory = memmgr_heap_get_max_free_block() < size ? NULL : malloc(size);
    if(memory) memset(memory, 0, size);
    return memory;
}

static void scan_draw(Canvas* canvas, void* context) {
    const ScanModel* model = context;
    char line[36];
    char value[34];
    canvas_clear(canvas);
    canvas_set_font(canvas, FontPrimary);
    switch(model->state) {
    case ScanUiStarting:
        canvas_draw_str(canvas, 2, 12, "Starting UHF scan");
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str(canvas, 2, 30, "Preparing storage and radio");
        break;
    case ScanUiLive:
        canvas_draw_str(canvas, 2, 11, "Recent sightings");
        canvas_set_font(canvas, FontSecondary);
        snprintf(
            line,
            sizeof(line),
            "Reads %lu   New %s%lu",
            (unsigned long)model->reads,
            model->unique_estimated ? "~" : "",
            (unsigned long)model->unique);
        canvas_draw_str(canvas, 2, 23, line);
        for(size_t i = 0; i < 3U; i++) {
            if(model->recent_len[i]) {
                scan_format_hex(value, 9U, model->recent[i], model->recent_len[i]);
                snprintf(
                    line,
                    sizeof(line),
                    "%c %.8s  %d",
                    model->pick && i == model->pick_row ? '>' : ' ',
                    value,
                    model->recent_rssi[i]);
                canvas_draw_str(canvas, 2, 33U + 9U * i, line);
            }
        }
        if(model->pick) {
            canvas_draw_str(canvas, 2, 63, "OK Hunt this tag   Back");
        } else {
            if(model->lost)
                snprintf(
                    line, sizeof(line), "%u%% lost %lu", model->fill, (unsigned long)model->lost);
            else
                snprintf(line, sizeof(line), "v Pick  %u%%", model->fill);
            canvas_draw_str(canvas, 2, 63, line);
            canvas_draw_str(canvas, 90, 63, "OK Stop");
        }
        break;
    case ScanUiProcessing:
        canvas_draw_str(canvas, 2, 12, model->message);
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_frame(canvas, 2, 22, 124, 11);
        canvas_draw_box(canvas, 4, 24, (uint32_t)model->permille * 120U / 1000U, 7);
        snprintf(
            line, sizeof(line), "%u%%   %u s", model->permille / 10U, (unsigned)model->seconds);
        canvas_draw_str(canvas, 2, 46, line);
        canvas_draw_str(canvas, 2, 62, "Back stop / cancel");
        break;
    case ScanUiList:
    case ScanUiTid:
    case ScanUiMenu:
        snprintf(
            line,
            sizeof(line),
            "%lu/%lu tags  %lu reads%s",
            (unsigned long)(model->rows ? model->row + 1U : 0U),
            (unsigned long)model->rows,
            (unsigned long)model->reads,
            model->incomplete ? " !" : "");
        canvas_draw_str(canvas, 2, 11, line);
        canvas_set_font(canvas, FontSecondary);
        if(model->state == ScanUiMenu) {
            static const char* const items[] = {"Hunt", "Read TID", "Save list"};
            for(size_t i = 0; i < 3U; i++) {
                snprintf(
                    line,
                    sizeof(line),
                    "%c %s",
                    model->menu == i ? '>' : ' ',
                    model->saved && i == 1U ? "TID locked" :
                    model->saved && i == 2U ? "Saved" :
                                              items[i]);
                canvas_draw_str(canvas, 3, 29U + 11U * i, line);
            }
        } else if(model->state == ScanUiTid || model->show_tid) {
            if(model->tid_len) {
                canvas_draw_str(canvas, 2, model->tid_len > 16U ? 20 : 31, "TID:");
                scan_draw_value(canvas, model->tid, model->tid_len, true);
            } else {
                canvas_draw_str(
                    canvas, 2, 34, model->tid_failed ? "TID read failed" : "TID not read yet");
            }
        } else if(model->epc_len) {
            scan_draw_value(canvas, model->epc, model->epc_len, false);
            snprintf(
                line, sizeof(line), "%lu reads  RSSI %d", (unsigned long)model->count, model->rssi);
            canvas_draw_str(canvas, 2, model->epc_len > 16U ? 53 : 52, line);
        } else {
            canvas_draw_str(canvas, 2, 35, "No tags found");
        }
        if(model->state == ScanUiList) canvas_draw_str(canvas, 2, 63, "</> EPC/TID   OK Menu");
        if(model->state == ScanUiTid) canvas_draw_str(canvas, 2, 63, "Back to list");
        break;
    case ScanUiHunt:
        canvas_draw_str(canvas, 2, 11, "Hunt selected tag");
        canvas_set_font(canvas, FontSecondary);
        scan_format_hex(
            value, sizeof(value), model->epc, model->epc_len < 8U ? model->epc_len : 8U);
        canvas_draw_str(canvas, 2, 29, value);
        snprintf(line, sizeof(line), "Signal %d dBm", model->rssi);
        canvas_draw_str(canvas, 2, 45, line);
        canvas_draw_str(canvas, 2, 63, "Back stops hunt");
        break;
    case ScanUiWarning:
        canvas_draw_str(canvas, 2, 12, model->incomplete ? "Incomplete scan" : "UHF scan");
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str(canvas, 2, 34, model->message);
        if(model->reads_at_risk) {
            if(model->reads_at_risk > 999999U)
                canvas_draw_str(canvas, 2, 47, "Many reads at risk");
            else {
                snprintf(
                    line,
                    sizeof(line),
                    "%llu reads at risk",
                    (unsigned long long)model->reads_at_risk);
                canvas_draw_str(canvas, 2, 47, line);
            }
        }
        canvas_draw_str(canvas, 2, 63, model->error ? "Back Exit" : "OK Continue   Back Exit");
        break;
    case ScanUiRecovery:
        canvas_draw_str(
            canvas,
            2,
            12,
            model->recovery_corrupt ? "Damaged previous scan" : "Previous scan found");
        canvas_set_font(canvas, FontSecondary);
        if(!model->recovery_corrupt) canvas_draw_str(canvas, 2, 32, "OK Organize old scan");
        canvas_draw_str(canvas, 2, 45, "Down Discard and scan");
        canvas_draw_str(canvas, 2, 63, "Back keeps old scan");
        break;
    }
}

static bool scan_input(InputEvent* event, void* context) {
    Scan* scan = context;
    if(event->type != InputTypeShort && event->type != InputTypeRepeat) return false;
    ScanAction action = ScanActionNone;
    switch(event->key) {
    case InputKeyOk:
        action = ScanActionOk;
        break;
    case InputKeyBack:
        action = ScanActionBack;
        break;
    case InputKeyUp:
        action = ScanActionUp;
        break;
    case InputKeyDown:
        action = ScanActionDown;
        break;
    case InputKeyLeft:
        action = ScanActionLeft;
        break;
    case InputKeyRight:
        action = ScanActionRight;
        break;
    default:
        break;
    }
    if(action != ScanActionNone) {
        ScanUiState state;
        with_view_model(scan->view, ScanModel * model, { state = model->state; }, false);
        if(action == ScanActionBack &&
           (state == ScanUiList || state == ScanUiWarning || state == ScanUiRecovery)) {
            scan->exit_callback(scan->exit_context);
            return true;
        }
        // The worker decides what a key means on the live screen: it may be picking a tag.
        if(state == ScanUiStarting && action == ScanActionBack) scan->stop_requested = true;
        if(state == ScanUiProcessing && action == ScanActionBack) {
            if(scan->finalizing)
                scan->cancel_processing = true;
            else
                scan->stop_requested = true;
        }
        furi_message_queue_put(scan->actions, &action, 0);
    }
    return action != ScanActionNone;
}

static uint32_t scan_lost(const Scan* scan) {
    uint32_t lost = scan->dropped;
    if(scan->radio)
        lost += seader_uhf_scan_radio_overruns(scan->radio) +
                seader_uhf_scan_radio_invalid_frames(scan->radio);
    return lost;
}

static void scan_live_model(Scan* scan) {
    uint32_t base_tags = 0, base_bytes = 0;
    seader_uhf_scan_file_base(scan->file, &base_tags, &base_bytes);
    uint32_t unique = seader_uhf_scan_unique_estimate(scan->table);
    // The last compaction counted exactly; the estimate only adds to it.
    if(unique < base_tags) unique = base_tags;
    size_t first = 0;
    if(scan->pick && scan->pick_cursor > 1U) {
        first = scan->pick_cursor - 1U;
        if(first + 3U > scan->recent_count) first = scan->recent_count - 3U;
    }
    uint32_t lost = scan_lost(scan);
    with_view_model(
        scan->view,
        ScanModel * model,
        {
            model->reads = scan->table->reads;
            model->unique = unique;
            model->unique_estimated = scan->table->spilled;
            model->fill = (uint8_t)(base_bytes / (SEADER_UHF_SCAN_BASE_LIMIT / 100U));
            model->lost = lost;
            model->pick = scan->pick;
            model->pick_row = (uint8_t)(scan->pick_cursor - first);
            for(size_t i = 0; i < 3U; i++) {
                size_t from = first + i;
                uint8_t len = from < scan->recent_count ? scan->recent_epc_len[from] : 0U;
                model->recent_len[i] = len < 4U ? len : 4U;
                if(len) {
                    memcpy(
                        model->recent[i],
                        scan->recent_epc[from] + len - model->recent_len[i],
                        model->recent_len[i]);
                    model->recent_rssi[i] = scan->recent_rssi[from];
                }
            }
        },
        true);
}

static void scan_update_live(Scan* scan, const SeaderUhfScanEvent* event) {
    size_t position = SCAN_RECENT;
    for(size_t i = 0; i < scan->recent_count; i++) {
        if(scan->recent_epc_len[i] == event->epc_len &&
           memcmp(scan->recent_epc[i], event->epc, event->epc_len) == 0) {
            position = i;
            break;
        }
    }
    if(scan->pick) {
        // The list holds still while the user is choosing from it.
        if(position < SCAN_RECENT) scan->recent_rssi[position] = event->rssi;
    } else {
        if(position == SCAN_RECENT) {
            if(scan->recent_count < SCAN_RECENT) scan->recent_count++;
            position = scan->recent_count - 1U;
        }
        for(size_t i = position; i > 0U; i--) {
            memcpy(scan->recent_epc[i], scan->recent_epc[i - 1U], SEADER_UHF_SCAN_EPC_MAX);
            scan->recent_epc_len[i] = scan->recent_epc_len[i - 1U];
            scan->recent_rssi[i] = scan->recent_rssi[i - 1U];
        }
        memcpy(scan->recent_epc[0], event->epc, event->epc_len);
        scan->recent_epc_len[0] = event->epc_len;
        scan->recent_rssi[0] = event->rssi;
    }
    uint32_t tick = furi_get_tick();
    if(tick - scan->last_redraw < 250U) return;
    scan->last_redraw = tick;
    scan_live_model(scan);
}

static void scan_observe(void* context, const SeaderUhfScanEvent* event) {
    Scan* scan = context;
    if(event->type == SeaderUhfScanEventError) {
        // A module error report costs at most the sightings of one round.
        scan->dropped++;
        return;
    }
    if(event->type != SeaderUhfScanEventTag) return;
    scan->invalid_base = seader_uhf_scan_radio_invalid_frames(scan->radio);
    bool fresh = false;
    SeaderUhfScanStatus status =
        seader_uhf_scan_observe(scan->table, event->epc, event->epc_len, event->rssi, &fresh);
    if(status == SeaderUhfScanFull) {
        // No room for a new tag until the next flush: one sighting is lost and counted.
        scan->dropped++;
        return;
    }
    if(status != SeaderUhfScanOk) {
        scan->incomplete = true;
        return;
    }
    scan->recent_total++;
    if(fresh) scan->recent_new++;
    scan_update_live(scan, event);
    uint32_t tick = furi_get_tick();
    if(fresh && tick - scan->last_beep > 250U) {
        notification_message(scan->notifications, &scan_found);
        scan->last_beep = tick;
    }
}

// Bad frames and overruns are counted and the parser resyncs. The link is given up only
// when nothing valid arrives between many bad frames in a row, or the module stays
// silent through several restarts of the inventory.
static bool scan_link_lost(Scan* scan) {
    return seader_uhf_scan_radio_invalid_frames(scan->radio) - scan->invalid_base >=
               SCAN_LINK_LOST ||
           seader_uhf_scan_radio_silent_restarts(scan->radio) >= SCAN_SILENT_LOST;
}

static void scan_rf_unconfirmed(Scan* scan) {
    if(scan->rf_off_unconfirmed) return;
    scan->rf_off_unconfirmed = true;
    // The host cuts board power now instead of waiting for the user to leave.
    if(scan->rf_fault_callback) scan->rf_fault_callback(scan->exit_context);
}

static bool scan_radio_end(Scan* scan) {
    if(!scan->radio) return true;
    bool stopped = !scan->rf_active || seader_uhf_scan_radio_stop(scan->radio, scan_observe, scan);
    scan->rf_active = false;
    scan->dropped = scan_lost(scan);
    if(!stopped) scan->incomplete = true;
    bool restored = !scan->radio_ready || seader_uhf_scan_radio_restore(scan->radio);
    bool closed = seader_uhf_scan_radio_close(scan->radio);
    bool rf_off = seader_uhf_scan_radio_is_off(scan->radio);
    if(!rf_off) scan_rf_unconfirmed(scan);
    seader_uhf_scan_radio_free(scan->radio);
    scan->radio = NULL;
    scan->radio_ready = false;
    scan->radio_restore_failed = !restored || !closed;
    if(!stopped || !restored || !closed) scan->incomplete = true;
    return rf_off;
}

static void scan_load_row(Scan* scan) {
    SeaderUhfScanRecord record = {0};
    if(scan->rows &&
       seader_uhf_scan_file_get_row(scan->file, scan->row, &record) != SeaderUhfScanOk) {
        scan_set_error(scan, "Unable to read tag list");
        return;
    }
    uint8_t tid_len = 0;
    uint8_t tid[32];
    if(scan->rows && seader_uhf_scan_file_get_tid(scan->file, scan->row, tid, &tid_len)) {
        memcpy(scan->tid, tid, tid_len);
        scan->tid_len = tid_len;
        scan->tid_valid = true;
        scan->tid_row = scan->row;
    }
    with_view_model(
        scan->view,
        ScanModel * model,
        {
            model->state = ScanUiList;
            model->row = scan->row;
            model->rows = scan->rows;
            model->count = record.count;
            model->epc_len = record.epc_len;
            memcpy(model->epc, record.epc, record.epc_len);
            model->rssi = record.last_rssi;
            model->show_tid = scan->show_tid;
            model->tid_len = scan->tid_valid && scan->tid_row == scan->row ? scan->tid_len : 0U;
            model->tid_failed = scan->tid_failed && scan->tid_row == scan->row;
            if(model->tid_len) memcpy(model->tid, scan->tid, model->tid_len);
            model->incomplete = scan->incomplete;
            model->saved = scan->saved;
        },
        true);
}

static bool scan_progress(void* context, uint16_t permille) {
    Scan* scan = context;
    uint32_t tick = furi_get_tick();
    if(tick - scan->last_redraw >= 100U || permille >= 1000U) {
        scan->last_redraw = tick;
        uint16_t seconds = (uint16_t)((tick - scan->progress_begin) / 1000U);
        with_view_model(
            scan->view,
            ScanModel * model,
            {
                model->permille = permille;
                model->seconds = seconds;
            },
            true);
    }
    return !scan->shutting_down && !scan->cancel_processing;
}

static void scan_processing(Scan* scan, const char* title) {
    scan->progress_begin = furi_get_tick();
    with_view_model(
        scan->view,
        ScanModel * model,
        {
            model->permille = 0;
            model->seconds = 0;
        },
        false);
    scan_model_state(scan, ScanUiProcessing, title);
}

static void scan_drop_uncommitted_at_limit(Scan* scan) {
    SeaderUhfScanRecord record;
    for(size_t i = 0; i < scan->table->used; i++) {
        if(seader_uhf_scan_recent(scan->table, i, &record)) scan->lost_reads += record.count;
    }
    seader_uhf_scan_table_init(scan->table);
    scan->incomplete = true;
    scan->limit_reached = true;
}

static void scan_finish(Scan* scan) {
    scan->finalizing = true;
    scan->cancel_processing = false;
    scan_processing(scan, "Organizing tags");
    if(scan->incomplete) seader_uhf_scan_file_mark_incomplete(scan->file);
    SeaderUhfScanStatus status =
        seader_uhf_scan_file_finish(scan->file, scan->table, scan_progress, scan);
    if(status == SeaderUhfScanFull) {
        scan_drop_uncommitted_at_limit(scan);
        seader_uhf_scan_file_mark_incomplete(scan->file);
        status = seader_uhf_scan_file_finish(scan->file, scan->table, scan_progress, scan);
    }
    scan->finalizing = false;
    if(status == SeaderUhfScanCancelled) {
        scan->processing_paused = true;
        scan_model_state(scan, ScanUiWarning, "Paused; OK resumes");
        return;
    }
    if(status == SeaderUhfScanNoSpace) {
        scan->processing_paused = true;
        scan->incomplete = true;
        scan_model_state(scan, ScanUiWarning, "Free SD space; OK retries");
        return;
    }
    if(status != SeaderUhfScanOk) {
        scan_set_error(scan, "List could not be finalized");
        return;
    }
    free(scan->table);
    scan->table = NULL;
    uint64_t reads = 0;
    uint32_t bytes = 0;
    bool complete = false;
    bool incomplete = false;
    seader_uhf_scan_file_totals(scan->file, &reads, &scan->rows, &bytes, &complete, &incomplete);
    scan->incomplete |= incomplete || !complete;
    scan->row = 0;
    with_view_model(scan->view, ScanModel * model, { model->reads = reads; }, true);
    scan_load_row(scan);
    if(scan->tag_limit) {
        scan_model_state(scan, ScanUiWarning, "Tag limit reached");
    } else if(scan->limit_reached) {
        char message[30];
        snprintf(
            message,
            sizeof(message),
            "Limit: %llu reads lost",
            (unsigned long long)scan->lost_reads);
        scan_model_state(scan, ScanUiWarning, message);
    } else if(scan->incomplete) {
        scan_model_state(scan, ScanUiWarning, "Saved prefix only");
    }
}

static bool scan_remove_current(Scan* scan) {
    seader_uhf_scan_file_close(scan->file);
    scan->file = NULL;
    static const char* const suffixes[] = {".0", ".1", ".idx", ".tid", ".manifest"};
    for(size_t i = 0; i < sizeof(suffixes) / sizeof(suffixes[0]); i++) {
        char path[110];
        snprintf(path, sizeof(path), "%s%s", scan->base_path, suffixes[i]);
        FS_Error result = storage_common_remove(scan->storage, path);
        if(result != FSE_OK && result != FSE_NOT_EXIST) return false;
    }
    return true;
}

static bool scan_begin_storage(Scan* scan) {
    scan->storage = furi_record_open(RECORD_STORAGE);
    if(!scan->storage) return false;
    FS_Error result = storage_common_mkdir(scan->storage, "/ext/apps_data/seader");
    if(result != FSE_OK && result != FSE_EXIST) return false;
    result = storage_common_mkdir(scan->storage, SCAN_DIR);
    if(result != FSE_OK && result != FSE_EXIST) return false;
    snprintf(scan->base_path, sizeof(scan->base_path), "%s", SCAN_CURRENT);
    char manifest_path[110];
    snprintf(manifest_path, sizeof(manifest_path), "%s.manifest", scan->base_path);
    FileInfo info;
    bool has_manifest = storage_common_stat(scan->storage, manifest_path, &info) == FSE_OK;
    scan->file = seader_uhf_scan_file_recover(scan->storage, scan->base_path);
    if(scan->file) {
        scan->recovered = true;
        return true;
    }
    if(has_manifest) {
        char data_path[110];
        bool has_data = false;
        for(char id = '0'; id <= '1'; id++) {
            snprintf(data_path, sizeof(data_path), "%s.%c", scan->base_path, id);
            has_data |= storage_common_stat(scan->storage, data_path, &info) == FSE_OK;
        }
        if(has_data) {
            scan->recovered = true;
            scan->recovery_corrupt = true;
            return true;
        }
        // Only a manifest is left, as after a save cut short: there is nothing to offer.
        if(!scan_remove_current(scan)) return false;
    }
    scan->file = seader_uhf_scan_file_begin(scan->storage, scan->base_path);
    return scan->file != NULL;
}

static bool scan_start_radio(Scan* scan) {
    if(!seader_uhf_scan_file_can_resume(scan->file)) {
        snprintf(scan->error, sizeof(scan->error), "SD reserve unavailable");
        return false;
    }
    scan_trace_heap("before radio alloc");
    scan->radio = seader_uhf_scan_radio_alloc();
    scan_trace_heap("after radio alloc");
    if(!scan->radio) {
        snprintf(scan->error, sizeof(scan->error), "Radio memory unavailable");
        return false;
    }
    if(!seader_uhf_scan_radio_open(
           scan->radio, &scan->scan_settings, &scan->ordinary, &scan->stop_requested)) {
        snprintf(
            scan->error,
            sizeof(scan->error),
            "UHF %s",
            seader_uhf_scan_radio_last_error(scan->radio));
        return false;
    }
    scan->radio_ready = true;
    scan->rf_active = seader_uhf_scan_radio_start(scan->radio);
    if(!scan->rf_active)
        snprintf(
            scan->error,
            sizeof(scan->error),
            "UHF %s",
            seader_uhf_scan_radio_last_error(scan->radio));
    return scan->rf_active;
}

static bool scan_discard_old(Scan* scan) {
    scan_trace_heap("before discard");
    if(!scan_remove_current(scan)) return false;
    scan->file = seader_uhf_scan_file_begin(scan->storage, scan->base_path);
    scan_trace_heap("after discard");
    return scan->file != NULL;
}

static void scan_start_failed(Scan* scan) {
    char message[40];
    snprintf(
        message, sizeof(message), "%s", scan->error[0] ? scan->error : "UHF radio unavailable");
    bool rf_off = scan_radio_end(scan);
    // Nothing was read, so an empty log must not come back as a previous scan.
    if(scan->file) scan_remove_current(scan);
    scan_set_error(
        scan,
        !rf_off                    ? SCAN_RF_MAY_BE_ON :
        scan->radio_restore_failed ? "UHF restore failed" :
                                     message);
}

static void scan_hunt_event(void* context, const SeaderUhfScanEvent* event) {
    Scan* scan = context;
    if(event->type != SeaderUhfScanEventTag) return;
    scan->invalid_base = seader_uhf_scan_radio_invalid_frames(scan->radio);
    if(event->epc_len != scan->hunt_epc_len ||
       memcmp(event->epc, scan->hunt_epc, scan->hunt_epc_len))
        return;
    if(scan->hunt_rssi == -127)
        scan->hunt_rssi = event->rssi;
    else
        scan->hunt_rssi = (scan->hunt_rssi * 3 + event->rssi) / 4;
    uint32_t tick = furi_get_tick();
    if(tick - scan->last_redraw >= 250U) {
        int8_t shown = (int8_t)scan->hunt_rssi;
        with_view_model(scan->view, ScanModel * model, { model->rssi = shown; }, true);
        scan->last_redraw = tick;
    }
    uint32_t interval = scan->hunt_rssi >= -45 ? 150U : scan->hunt_rssi >= -60 ? 350U : 700U;
    if(tick - scan->last_beep >= interval) {
        notification_message(
            scan->notifications, scan->hunt_rssi >= -60 ? &scan_hunt_near : &scan_hunt_far);
        scan->last_beep = tick;
    }
}

// Runs the hunt screen until a key ends it. False means the link was lost.
static bool scan_hunt_loop(Scan* scan) {
    scan->hunt_rssi = -127;
    scan->invalid_base = seader_uhf_scan_radio_invalid_frames(scan->radio);
    with_view_model(
        scan->view,
        ScanModel * model,
        {
            model->state = ScanUiHunt;
            model->rssi = -127;
            model->epc_len = scan->hunt_epc_len;
            memcpy(model->epc, scan->hunt_epc, scan->hunt_epc_len);
        },
        true);
    while(!scan->shutting_down) {
        seader_uhf_scan_radio_drain(scan->radio, scan_hunt_event, scan, 512U);
        if(scan_link_lost(scan)) return false;
        ScanAction action;
        if(furi_message_queue_get(scan->actions, &action, 10U) == FuriStatusOk &&
           (action == ScanActionBack || action == ScanActionStop || action == ScanActionOk))
            break;
    }
    return true;
}

// Homes in on one of the recent tags without ending the scan. False ends the scan.
static bool scan_live_hunt(Scan* scan) {
    scan->hunt_epc_len = scan->recent_epc_len[scan->pick_cursor];
    memcpy(scan->hunt_epc, scan->recent_epc[scan->pick_cursor], scan->hunt_epc_len);
    bool ok = seader_uhf_scan_radio_stop(scan->radio, scan_observe, scan);
    scan->rf_active = false;
    if(ok && seader_uhf_scan_radio_hunt(scan->radio, scan->hunt_epc, scan->hunt_epc_len)) {
        scan->rf_active = true;
        ok = scan_hunt_loop(scan);
        if(!seader_uhf_scan_radio_stop(scan->radio, NULL, NULL)) ok = false;
        scan->rf_active = false;
    } else {
        ok = false;
    }
    // An inventory resumed with the select still set would see one tag only.
    if(!seader_uhf_scan_radio_clear_select(scan->radio)) ok = false;
    if(ok && !scan->stop_requested) {
        ok = seader_uhf_scan_radio_start(scan->radio);
        scan->rf_active = ok;
        scan->invalid_base = seader_uhf_scan_radio_invalid_frames(scan->radio);
    }
    if(!ok) scan->incomplete = true;
    return ok;
}

static void scan_live(Scan* scan) {
    // Keys pressed on an earlier screen must not stop the scan as it starts.
    if(!scan->stop_requested) furi_message_queue_reset(scan->actions);
    scan_model_state(scan, ScanUiLive, NULL);
    while(!scan->stop_requested && !scan->shutting_down && !scan->failed) {
        seader_uhf_scan_radio_drain(scan->radio, scan_observe, scan, 512U);
        if(scan->incomplete || scan_link_lost(scan)) {
            scan->incomplete = true;
            break;
        }
        if(scan->table->used >= SCAN_HIGH_WATER) {
            if(!seader_uhf_scan_radio_stop(scan->radio, scan_observe, scan))
                scan->incomplete = true;
            scan->rf_active = false;
            if(scan->incomplete) break;
            scan_processing(scan, "Saving batch");
            SeaderUhfScanStatus status =
                seader_uhf_scan_file_append_table(scan->file, scan->table, 0U);
            if(status != SeaderUhfScanOk) {
                if(status == SeaderUhfScanFull) {
                    scan_drop_uncommitted_at_limit(scan);
                } else if(status == SeaderUhfScanNoSpace) {
                    scan->incomplete = true;
                } else {
                    scan_set_error(scan, "Storage write failed");
                }
                break;
            }
            scan->recent_new = 0;
            scan->recent_total = 0;
            if(seader_uhf_scan_file_needs_compaction(scan->file)) {
                // Folding the runs together now keeps the work left at Stop to one pass.
                status =
                    seader_uhf_scan_file_compact(scan->file, scan->table, scan_progress, scan);
                if(status == SeaderUhfScanCancelled) break;
                if(status == SeaderUhfScanNoSpace) {
                    scan->incomplete = true;
                    break;
                }
                if(status != SeaderUhfScanOk) {
                    scan_set_error(scan, "Storage write failed");
                    break;
                }
                uint32_t base_bytes = 0;
                seader_uhf_scan_file_base(scan->file, NULL, &base_bytes);
                if(base_bytes > SEADER_UHF_SCAN_BASE_LIMIT) {
                    scan->tag_limit = true;
                    break;
                }
            }
            if(!seader_uhf_scan_file_can_resume(scan->file)) {
                scan->incomplete = true;
                break;
            }
            if(scan->stop_requested) break;
            if(!seader_uhf_scan_radio_start(scan->radio)) {
                scan->incomplete = true;
                break;
            }
            scan->rf_active = true;
            scan_model_state(scan, ScanUiLive, NULL);
        }
        ScanAction action;
        if(furi_message_queue_get(scan->actions, &action, 10U) != FuriStatusOk) continue;
        if(action == ScanActionStop) {
            scan->stop_requested = true;
        } else if(!scan->pick) {
            if(action == ScanActionOk || action == ScanActionBack) {
                scan->stop_requested = true;
            } else if((action == ScanActionUp || action == ScanActionDown) && scan->recent_count) {
                scan->pick_cursor = 0;
                scan->pick = true;
                scan_live_model(scan);
            }
        } else if(action == ScanActionOk) {
            bool resumed = scan_live_hunt(scan);
            scan->pick = false;
            if(!resumed) break;
            scan_model_state(scan, ScanUiLive, NULL);
            scan_live_model(scan);
        } else {
            if(action == ScanActionBack) scan->pick = false;
            if(action == ScanActionUp && scan->pick_cursor) scan->pick_cursor--;
            if(action == ScanActionDown && scan->pick_cursor + 1U < scan->recent_count)
                scan->pick_cursor++;
            scan_live_model(scan);
        }
    }
    scan->pick = false;
    // Closing a radio that has stopped answering takes many seconds of retries.
    if(scan->incomplete) scan_processing(scan, "Stopping radio");
    scan_trace_heap("before scan radio end");
    bool rf_off = scan_radio_end(scan);
    scan_trace_heap("after scan radio end");
    if(scan->file) {
        if(scan->shutting_down || !rf_off) {
            // The table is final once the radio is closed, so its rows are still kept.
            if(scan->table->used) seader_uhf_scan_file_append_table(scan->file, scan->table, 0U);
            seader_uhf_scan_file_mark_incomplete(scan->file);
        } else if(scan->failed)
            seader_uhf_scan_file_mark_incomplete(scan->file);
        else {
            scan_trace_heap("before scan finish");
            scan_finish(scan);
            scan_trace_heap("after scan finish");
            if(scan->radio_restore_failed && !scan->failed && !scan->processing_paused)
                scan_model_state(scan, ScanUiWarning, "UHF restore failed");
        }
    }
    if(!rf_off) scan_set_error(scan, SCAN_RF_MAY_BE_ON);
}

static void scan_hunt(Scan* scan) {
    SeaderUhfScanRecord record = {0};
    if(!scan->rows ||
       seader_uhf_scan_file_get_row(scan->file, scan->row, &record) != SeaderUhfScanOk)
        return;
    scan->hunt_epc_len = record.epc_len;
    memcpy(scan->hunt_epc, record.epc, record.epc_len);
    scan->radio = seader_uhf_scan_radio_alloc();
    if(!scan->radio ||
       !seader_uhf_scan_radio_open(scan->radio, &scan->scan_settings, &scan->ordinary, NULL) ||
       !seader_uhf_scan_radio_hunt(scan->radio, record.epc, record.epc_len)) {
        bool closed = true;
        bool rf_off = true;
        if(scan->radio) {
            closed = seader_uhf_scan_radio_close(scan->radio);
            rf_off = seader_uhf_scan_radio_is_off(scan->radio);
            if(!rf_off) scan_rf_unconfirmed(scan);
            seader_uhf_scan_radio_free(scan->radio);
            scan->radio = NULL;
        }
        scan_set_error(
            scan,
            !rf_off ? SCAN_RF_MAY_BE_ON :
            !closed ? "UHF restore failed" :
                      "Hunt unavailable");
        return;
    }
    bool link_lost = !scan_hunt_loop(scan);
    bool stopped = seader_uhf_scan_radio_stop(scan->radio, NULL, NULL);
    bool select_cleared = seader_uhf_scan_radio_clear_select(scan->radio);
    bool restored = seader_uhf_scan_radio_restore(scan->radio);
    bool closed = seader_uhf_scan_radio_close(scan->radio);
    bool rf_off = seader_uhf_scan_radio_is_off(scan->radio);
    if(!rf_off) scan_rf_unconfirmed(scan);
    seader_uhf_scan_radio_free(scan->radio);
    scan->radio = NULL;
    if(scan->shutting_down) return;
    if(!rf_off) {
        scan_set_error(scan, SCAN_RF_MAY_BE_ON);
        return;
    }
    if(!stopped || link_lost) {
        scan_set_error(scan, "Hunt link stopped");
        return;
    }
    if(!select_cleared || !restored || !closed) {
        scan_set_error(scan, "UHF restore failed");
        return;
    }
    scan_load_row(scan);
}

static void scan_read_tid(Scan* scan) {
    SeaderUhfScanRecord record = {0};
    if(!scan->rows ||
       seader_uhf_scan_file_get_row(scan->file, scan->row, &record) != SeaderUhfScanOk)
        return;
    scan->radio = seader_uhf_scan_radio_alloc();
    size_t tid_len = 0;
    bool opened = scan->radio && seader_uhf_scan_radio_open(
                                     scan->radio, &scan->scan_settings, &scan->ordinary, NULL);
    bool ok = opened &&
              seader_uhf_scan_radio_read_tid(
                  scan->radio, record.epc, record.epc_len, scan->tid, sizeof(scan->tid), &tid_len);
    bool rf_off = true;
    bool restored = true;
    bool closed = true;
    if(scan->radio) {
        if(opened) restored = seader_uhf_scan_radio_restore(scan->radio);
        closed = seader_uhf_scan_radio_close(scan->radio);
        rf_off = seader_uhf_scan_radio_is_off(scan->radio);
        if(!rf_off) scan_rf_unconfirmed(scan);
        seader_uhf_scan_radio_free(scan->radio);
        scan->radio = NULL;
    }
    if(!rf_off) {
        scan_set_error(scan, SCAN_RF_MAY_BE_ON);
        return;
    }
    if(!restored || !closed) {
        scan_set_error(scan, "UHF restore failed");
        return;
    }
    scan->tid_valid = ok && tid_len <= sizeof(scan->tid);
    scan->tid_failed = !scan->tid_valid;
    scan->tid_row = scan->row;
    scan->tid_len = scan->tid_valid ? (uint8_t)tid_len : 0U;
    if(scan->tid_valid && !scan->saved &&
       !seader_uhf_scan_file_set_tid(scan->file, scan->row, scan->tid, scan->tid_len)) {
        scan->tid_valid = false;
        scan->tid_len = 0;
    }
    scan_load_row(scan);
    scan_model_state(scan, ScanUiTid, NULL);
}

static void scan_save(Scan* scan) {
    char path[112];
    if(scan->saved) {
        scan_model_state(scan, ScanUiWarning, "List already saved");
        return;
    }
    uint32_t now = furi_hal_rtc_get_timestamp();
    FileInfo info;
    bool found = false;
    for(uint8_t i = 0; i < 100U; i++) {
        snprintf(path, sizeof(path), SCAN_DIR "/s%lu_%u.uhflist", (unsigned long)now, i);
        if(storage_common_stat(scan->storage, path, &info) == FSE_NOT_EXIST) {
            found = true;
            break;
        }
    }
    if(!found) {
        scan_set_error(scan, "No list name available");
        return;
    }
    if(!seader_uhf_scan_file_save(scan->file, path)) {
        scan_set_error(scan, "Could not save list");
        return;
    }
    scan->saved = true;
    scan_load_row(scan);
    scan_model_state(scan, ScanUiWarning, "List saved");
}

static void scan_list_actions(Scan* scan) {
    ScanAction action;
    while(!scan->shutting_down) {
        if(furi_message_queue_get(scan->actions, &action, 100U) != FuriStatusOk) continue;
        ScanUiState state;
        with_view_model(scan->view, ScanModel * model, { state = model->state; }, false);
        if(state == ScanUiWarning) {
            if(action == ScanActionOk) {
                if(scan->processing_paused) {
                    scan->processing_paused = false;
                    scan_finish(scan);
                } else if(!scan->failed && scan->file) {
                    scan_load_row(scan);
                }
            }
            continue;
        }
        if(state == ScanUiTid) {
            if(action == ScanActionBack || action == ScanActionOk) scan_load_row(scan);
            continue;
        }
        if(state == ScanUiMenu) {
            if(action == ScanActionBack) {
                scan_load_row(scan);
            } else if(action == ScanActionUp && scan->menu) {
                scan->menu--;
            } else if(action == ScanActionDown && scan->menu < 2U) {
                scan->menu++;
            } else if(action == ScanActionOk) {
                if(scan->menu == 0U)
                    scan_hunt(scan);
                else if(scan->menu == 1U) {
                    if(!scan->saved) scan_read_tid(scan);
                } else if(!scan->saved)
                    scan_save(scan);
            }
            with_view_model(scan->view, ScanModel * model, { model->menu = scan->menu; }, true);
            continue;
        }
        if(action == ScanActionBack) {
            continue;
        }
        if(action == ScanActionUp && scan->row) scan->row--;
        if(action == ScanActionDown && scan->row + 1U < scan->rows) scan->row++;
        if(action == ScanActionLeft || action == ScanActionRight) scan->show_tid = !scan->show_tid;
        if(action == ScanActionOk) {
            scan->menu = 0;
            with_view_model(scan->view, ScanModel * model, { model->menu = 0; }, false);
            scan_model_state(scan, ScanUiMenu, NULL);
        } else {
            scan_load_row(scan);
        }
    }
}

static int32_t scan_worker(void* context) {
    Scan* scan = context;
    scan_trace_heap("worker start");
    scan->table = scan_try_alloc(sizeof(SeaderUhfScanTable));
    scan_trace_heap("after table alloc");
    if(scan->table) seader_uhf_scan_table_init(scan->table);
    scan->notifications = furi_record_open(RECORD_NOTIFICATION);
    if(!scan->table) {
        scan_set_error(scan, "Out of memory");
    } else if(!scan_begin_storage(scan)) {
        scan_set_error(scan, "SD card unavailable");
    } else if(scan->recovered) {
        // A key pressed before the prompt appeared must not answer it, nor cancel what
        // the prompt goes on to start.
        furi_message_queue_reset(scan->actions);
        scan->stop_requested = false;
        scan_model_state(scan, ScanUiRecovery, NULL);
        ScanAction action;
        while(!scan->shutting_down) {
            if(furi_message_queue_get(scan->actions, &action, 100U) == FuriStatusOk &&
               (action == ScanActionDown || (action == ScanActionOk && !scan->recovery_corrupt)))
                break;
        }
        if(!scan->shutting_down) {
            if(action == ScanActionOk) {
                bool complete = false;
                bool incomplete = false;
                seader_uhf_scan_file_totals(scan->file, NULL, NULL, NULL, &complete, &incomplete);
                scan->incomplete = incomplete || !complete;
                if(!complete) seader_uhf_scan_file_mark_incomplete(scan->file);
                scan_finish(scan);
            } else if(!scan_discard_old(scan)) {
                scan_set_error(scan, "Could not discard scan");
            } else if(!scan_start_radio(scan)) {
                scan_start_failed(scan);
            } else {
                scan_live(scan);
            }
        }
    } else if(!scan_start_radio(scan)) {
        bool cancelled = scan->stop_requested;
        scan_start_failed(scan);
        // Back while starting leaves the scan; there is nothing to show.
        if(cancelled && !scan->shutting_down && !scan->rf_off_unconfirmed)
            scan->exit_callback(scan->exit_context);
    } else {
        scan_live(scan);
    }
    if(!scan->shutting_down) scan_list_actions(scan);
    return 0;
}

static void* scan_alloc(
    const SeaderUhfSettings* settings,
    SeaderUhfScanExitCallback callback,
    SeaderUhfScanExitCallback rf_fault_callback,
    void* context) {
    if(!settings || !callback) return NULL;
    Scan* scan = scan_try_alloc(sizeof(Scan));
    if(!scan) return NULL;
    scan->ordinary = *settings;
    scan->scan_settings = *settings;
    seader_uhf_settings_scan_profile(&scan->scan_settings);
    scan->exit_callback = callback;
    scan->rf_fault_callback = rf_fault_callback;
    scan->exit_context = context;
    scan->actions = furi_message_queue_alloc(12U, sizeof(ScanAction));
    scan->view = view_alloc();
    view_allocate_model(scan->view, ViewModelTypeLocking, sizeof(ScanModel));
    view_set_context(scan->view, scan);
    view_set_draw_callback(scan->view, scan_draw);
    view_set_input_callback(scan->view, scan_input);
    scan_model_state(scan, ScanUiStarting, NULL);
    return scan;
}

static bool scan_begin(void* context) {
    Scan* scan = context;
    if(!scan || scan->started) return false;
    scan->started = true;
    scan->thread = furi_thread_alloc_ex("UhfScan", SCAN_STACK_BYTES, scan_worker, scan);
    furi_thread_start(scan->thread);
    return true;
}

static void scan_request_stop(void* context) {
    Scan* scan = context;
    if(!scan) return;
    scan->stop_requested = true;
    ScanAction action = ScanActionStop;
    furi_message_queue_put(scan->actions, &action, 0);
}

static bool scan_free(void* context) {
    Scan* scan = context;
    if(!scan) return true;
    // Set first: the worker reads this to tell an exit from a user Stop.
    scan->shutting_down = true;
    scan_request_stop(scan);
    if(scan->thread) {
        furi_thread_join(scan->thread);
        furi_thread_free(scan->thread);
    }
    if(scan->radio) scan_radio_end(scan);
    bool rf_off_confirmed = !scan->rf_off_unconfirmed;
    if(scan->file) seader_uhf_scan_file_close(scan->file);
    if(scan->storage) furi_record_close(RECORD_STORAGE);
    if(scan->notifications) {
        // The beep sequences live in this plugin: wait for any still queued.
        notification_message_block(scan->notifications, &sequence_empty);
        furi_record_close(RECORD_NOTIFICATION);
    }
    free(scan->table);
    view_free(scan->view);
    furi_message_queue_free(scan->actions);
    free(scan);
    return rf_off_confirmed;
}

static View* scan_get_view(void* context) {
    Scan* scan = context;
    return scan ? scan->view : NULL;
}

static const char* scan_last_error(const void* context) {
    const Scan* scan = context;
    return scan ? scan->error : "Scan unavailable";
}

static const PluginUhfScan scan_plugin = {
    .name = "UHF Scan",
    .alloc = scan_alloc,
    .free = scan_free,
    .begin = scan_begin,
    .request_stop = scan_request_stop,
    .get_view = scan_get_view,
    .last_error = scan_last_error,
};

static const FlipperAppPluginDescriptor scan_descriptor = {
    .appid = UHF_SCAN_PLUGIN_APP_ID,
    .ep_api_version = UHF_SCAN_PLUGIN_API_VERSION,
    .entry_point = &scan_plugin,
};

const FlipperAppPluginDescriptor* plugin_uhf_scan_ep(void) {
    return &scan_descriptor;
}
