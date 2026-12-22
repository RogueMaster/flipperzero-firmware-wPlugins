#include "line_reader.h"
#include "sd_store.h"
#include "menu.h"
#include "about.h"
#include "about_info.h"
#include "version.h"
#include "fw_build_info.h"
#include "menu_status.h"
#include "traffic_view.h"
#include "auto_view.h"
#include "auto_report.h"
#include "batch_view.h"
#include "batch_report.h"
#include "footer.h"
#include "scroll_text.h"
#include "usb_callback_guard.h"
#include <furi.h>
#include <furi_hal.h>
#include <furi_hal_usb_cdc.h>
#include <datetime/datetime.h>
#include <cli/cli_vcp.h>
#include <expansion/expansion.h>
#include <gui/gui.h>
#include <gui/elements.h>
#include <input/input.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    UartRxCapacity = 8192,
    UsbTxCapacity = 2048
};

typedef struct {
    InputKey key;
    FwMenuBindings shown;
} MenuInput;

typedef struct {
    FuriHalSerialHandle* serial;
    FuriStreamBuffer* uart_rx;
    FuriStreamBuffer* usb_tx;
    FuriMessageQueue* input;
    FuriMutex* screen_lock;
    atomic_bool uart_lost, usb_ready, usb_busy, usb_reset;
    uint8_t usb_packet[CDC_DATA_SZ];
    bool usb_zlp_pending;
    bool usb_lost, board_ready, exit_requested, last_cr, input_invalid, reset_after_abort;
    bool elapsed_only, hil, hil_exit_queued, no_usb;
    FwClockSource capture_clock;
    uint32_t exit_at, epoch, epoch_set_at, text_started_at;
    char input_line[128];
    char requested_name[FW_FILENAME_MAX + 1];
    size_t input_used;
    FwLines lines;
    FwRecorder recorder;
    FwTraffic traffic;
    FwAuto automation;
    FwSaveScratch save_scratch;
    FwAutoReport auto_report;
    FwBatch batch;
    FwBatchReport batch_report;
    FwDiscovery discovery;
    FwMenu menu;
    FwBoardInfo board_info;
    FwMenuActivity menu_status;
    FwMenuView screen;
    FwMenuBindings shown;
    FwStore store;
    File* log;
} App;

/* App and queue payloads only: RTOS/file objects, loaded code, and the thread
 * stack consume additional RAM. Keep this fixed reservation from creeping up. */
_Static_assert(
    sizeof(App) + UartRxCapacity + UsbTxCapacity <= 42 * 1024,
    "App state and queues exceed the RAM budget");

static void output_bytes(App* a, const uint8_t* data, size_t size) {
    if(!atomic_load(&a->usb_ready)) return;
    if(furi_stream_buffer_send(a->usb_tx, data, size, 0) != size) a->usb_lost = true;
}
static void output(App* a, const char* text) {
    output_bytes(a, (const uint8_t*)text, strlen(text));
}
static void log_bytes(App* a, const uint8_t* data, size_t size) {
    if(!storage_file_is_open(a->log)) return;
    if(storage_file_write(a->log, data, size) != size) {
        storage_file_close(a->log);
        output(a, "\r\nerror: session log write failed; logging disabled\r\n");
    }
}
static void say(void* context, const char* text) {
    App* a = context;
    output(a, text);
    output(a, "\r\n");
    log_bytes(a, (const uint8_t*)text, strlen(text));
    log_bytes(a, (const uint8_t*)"\r\n", 2);
}
static bool board_send(void* context, const char* command) {
    App* a = context;
    if(!fw_command(command)) return false;
    a->board_ready = false;
    fw_traffic_sent(&a->traffic, command);
    furi_hal_serial_tx(a->serial, (const uint8_t*)command, strlen(command));
    furi_hal_serial_tx(a->serial, (const uint8_t*)"\r", 1);
    return true;
}
static bool sink_write(void* context, const uint8_t* data, size_t size) {
    App* a = context;
    return fw_traffic_active(&a->traffic) ? fw_traffic_write(&a->traffic, data, size) :
                                            fw_store_write(&a->store, data, size);
}
static bool terminal_prepare(void* context) {
    App* a = context;
    const FwAp* ap = a->discovery.target_valid ? &a->discovery.selected : NULL;
    if(fw_store_open_capture(
           &a->store,
           a->requested_name,
           1,
           ap ? ap->ssid : NULL,
           ap ? ap->mac : NULL,
           a->recorder.info.epoch,
           a->capture_clock))
        return true;
    a->store.name[0] = 0;
    return false;
}
static bool sink_finish(void* context, const FwCaptureInfo* info) {
    App* a = context;
    if(fw_traffic_active(&a->traffic)) return fw_traffic_attempt_finish(&a->traffic, info);
    if(!fw_store_finish(&a->store, info)) return false;
    say(a, a->store.path);
    return true;
}
static void store_abandon(void* context, const char* reason) {
    UNUSED(reason);
    fw_store_close(&((App*)context)->store);
}
static void sink_abandon(void* context, const char* reason) {
    App* a = context;
    if(fw_traffic_active(&a->traffic))
        fw_traffic_abandon(&a->traffic, reason);
    else
        store_abandon(context, reason);
}
static bool traffic_open(void* context) {
    App* a = context;
    if(!fw_store_open_capture(
           &a->store,
           NULL,
           a->traffic.deauth ? 3 : 1,
           a->discovery.selected.ssid,
           a->traffic.bssid,
           a->traffic.epoch,
           a->capture_clock))
        return false;
    say(a, a->store.path);
    return true;
}
static bool traffic_write(void* context, const uint8_t* data, size_t size) {
    return fw_store_write(&((App*)context)->store, data, size);
}
static bool traffic_finish(void* context, const FwCaptureInfo* info) {
    App* a = context;
    if(!fw_store_finish(&a->store, info)) return false;
    say(a, a->store.path);
    return true;
}

static bool auto_begin(void* context, const FwAuto* run) {
    return fw_auto_report_open(&((App*)context)->auto_report, run);
}
static bool auto_checkpoint(void* context, const FwAuto* run, bool final) {
    App* a = context;
    bool ok = fw_auto_report_save(&a->auto_report, run, final);
    if(final && ok) {
        say(a, run->reason);
        say(a, a->auto_report.path);
        say(a, a->auto_report.json_path);
    }
    return ok;
}
static const char* auto_filename(void* context) {
    App* a = context;
    return a->traffic.attempt ? a->store.name : "";
}
static bool batch_begin(void* context, const FwBatch* run) {
    return fw_batch_report_open(&((App*)context)->batch_report, run);
}
static bool batch_checkpoint(void* context, const FwBatch* run, bool final) {
    App* a = context;
    bool ok = fw_batch_report_save(&a->batch_report, run, final);
    if(final && ok) {
        say(a, run->reason);
        say(a, a->batch_report.path);
        say(a, a->batch_report.json_path);
    }
    return ok;
}
static const char* batch_ap_report(void* context) {
    App* a = context;
    return a->automation.report_ok ? a->auto_report.json_path : a->auto_report.json_partial;
}

static void uart_callback(FuriHalSerialHandle* handle, FuriHalSerialRxEvent event, void* context) {
    App* a = context;
    if(event & FuriHalSerialRxEventData) {
        uint8_t byte = furi_hal_serial_async_rx(handle);
        if(furi_stream_buffer_send(a->uart_rx, &byte, 1, 0) != 1)
            atomic_store(&a->uart_lost, true);
    }
    if(event & (FuriHalSerialRxEventOverrunError | FuriHalSerialRxEventFrameError |
                FuriHalSerialRxEventNoiseError | FuriHalSerialRxEventParityError))
        atomic_store(&a->uart_lost, true);
}
static void usb_sent(void* context) {
    atomic_store(&((App*)context)->usb_busy, false);
}
static void usb_received(void* context) {
    UNUSED(context);
}
static void usb_state(void* context, CdcState state) {
    App* a = context;
    if(state == CdcStateDisconnected) {
        atomic_store(&a->usb_ready, false);
        atomic_store(&a->usb_busy, false);
        atomic_store(&a->usb_reset, true);
    }
}
static void usb_control(void* context, CdcCtrlLine state) {
    App* a = context;
    bool ready = (state & CdcCtrlLineDTR) != 0;
    if(atomic_exchange(&a->usb_ready, ready) != ready) atomic_store(&a->usb_reset, true);
}
static CdcCallbacks usb_callbacks = {usb_sent, usb_received, usb_state, usb_control, NULL};

static void board_line(void* context, const char* text) {
    App* a = context;
    fw_board_info_line(&a->board_info, text);
    if(!strncmp(text, "ready:", 6)) {
        fw_batch_fault(&a->batch, "Board restarted", furi_get_tick());
        fw_auto_fault(&a->automation, "Board restarted", furi_get_tick());
        fw_discovery_invalidate(&a->discovery);
        fw_traffic_fault(&a->traffic, "Board restarted; automatic retry cancelled");
        fw_discovery_fault(&a->discovery, "Board restarted; scan again", furi_get_tick());
    }
    fw_menu_status_line(&a->menu_status, text, furi_get_tick());
    fw_batch_line(&a->batch, text);
    fw_discovery_line(&a->discovery, text);
    fw_traffic_line(&a->traffic, text);
    if(fw_recorder_active(&a->recorder)) fw_recorder_line(&a->recorder, text);
}
static void board_prompt(void* context) {
    App* a = context;
    a->board_ready = true;
    fw_board_info_prompt(&a->board_info);
    fw_batch_prompt(&a->batch);
    fw_recorder_prompt(&a->recorder);
    fw_traffic_prompt(&a->traffic);
    fw_discovery_prompt(&a->discovery);
}
static void board_overflow(void* context) {
    App* a = context;
    a->board_info = (FwBoardInfo){.state = FwInfoInvalid};
    fw_batch_fault(&a->batch, "Invalid UART data", furi_get_tick());
    fw_auto_fault(&a->automation, "Invalid UART data", furi_get_tick());
    fw_recorder_abort(&a->recorder, "error: invalid/oversized UART line; partial retained");
    fw_traffic_fault(&a->traffic, "Invalid UART data; retries cancelled");
    fw_discovery_fault(&a->discovery, "Invalid UART data; check board", furi_get_tick());
    fw_discovery_invalidate(&a->discovery);
}

static bool capture_epoch(App* a, uint32_t now, uint32_t* epoch) {
    if(a->epoch) {
        uint64_t advanced = (uint64_t)a->epoch + (now - a->epoch_set_at) / 1000u;
        if(advanced > FW_EPOCH_MAX) return false;
        *epoch = (uint32_t)advanced;
        a->capture_clock = FwClockSupplied;
    } else if(a->elapsed_only) {
        *epoch = 0;
        a->capture_clock = FwClockElapsed;
    } else {
        DateTime local;
        furi_hal_rtc_get_datetime(&local);
        if(!datetime_validate_datetime(&local) ||
           !fw_vilnius_utc(datetime_datetime_to_timestamp(&local), epoch))
            return false;
        a->capture_clock = FwClockVilnius;
    }
    return true;
}

static void sd_help(App* a) {
    say(a, "sd info | capture <seconds:1..600> [name.pcapng|name.pcap] | status | stop | ls");
    say(a, "sd log on|off - readable session log on SD (optional)");
    say(a, "sd epoch auto|<unix_seconds>|0 - default: Lithuanian RTC converted to UTC");
    say(a, "auto: Europe/Vilnius; 0: elapsed only and utc-unset filenames");
    say(a, "Existing board commands remain available; use help for their syntax");
}

static void sd_status(App* a) {
    char text[240];
    FwRecorder* r = &a->recorder;
    FwTraffic* t = &a->traffic;
    if(fw_batch_active(&a->batch)) {
        snprintf(
            text,
            sizeof(text),
            "BATCH state=%s completed=%u/%u valid=%u",
            fw_batch_phase_name(a->batch.phase),
            a->batch.completed,
            a->batch.count,
            fw_batch_count(&a->batch, FwBatchValid));
        say(a, text);
    }
    if(fw_auto_active(&a->automation)) {
        snprintf(
            text,
            sizeof(text),
            "AUTO state=%s clients=%u tried=%u saved=%u",
            fw_auto_phase_name(a->automation.phase),
            a->automation.count,
            a->automation.completed,
            a->automation.saved);
        say(a, text);
    }
    if(t->phase != FwTrafficIdle) {
        const char* state = fw_traffic_active(t) ? "recording" : t->saved ? "complete" : "partial";
        snprintf(
            text,
            sizeof(text),
            "SD state=%s file=%s attempts=%u/%u packets=%lu bytes=%lu validation=%s",
            state,
            a->store.name[0] ? a->store.name : "none",
            t->attempt,
            t->deauth ? 3 : 1,
            (unsigned long)t->join.records,
            (unsigned long)t->join.bytes,
            fw_validation_name(t->result.state));
        say(a, text);
        return;
    }
    const char* state = fw_recorder_pending(r) ? "checking" :
                        fw_recorder_active(r)  ? "recording" :
                        r->phase == FwDone     ? "complete" :
                        r->phase == FwFailed   ? "failed" :
                                                 "idle";
    snprintf(
        text,
        sizeof(text),
        "SD state=%s file=%s id=%lu packets=%lu bytes=%lu dropped=%lu",
        state,
        a->store.name[0] ? a->store.name : "none",
        (unsigned long)r->info.id,
        (unsigned long)r->pcap.records,
        (unsigned long)r->pcap.bytes,
        (unsigned long)r->info.dropped);
    say(a, text);
    if(r->phase == FwFailed) say(a, r->error);
}

static void sd_list(App* a) {
    File* dir = storage_file_alloc(a->store.storage);
    if(storage_dir_open(dir, FW_CAPTURES)) {
        FileInfo info;
        char name[FW_DIR_NAME_SIZE], text[100];
        unsigned count = 0;
        while(count < 100 && storage_dir_read(dir, &info, name, sizeof(name))) {
            /* Only our restricted filenames are echoed to the terminal. */
            if(!file_info_is_dir(&info) && fw_filename(name)) {
                snprintf(text, sizeof(text), "%s %llu bytes", name, (unsigned long long)info.size);
                say(a, text);
                ++count;
            }
        }
        say(a,
            count == 100 ? "List limited to 100 files; use qFlipper for all files" : "OK sd ls");
        storage_dir_close(dir);
    } else
        say(a, "No capture folder available");
    storage_file_free(dir);
}

static void log_enable(App* a) {
    if(storage_file_is_open(a->log)) {
        say(a, "Session logging already enabled");
        return;
    }
    if(!fw_store_directories(a->store.storage)) {
        say(a, "error: SD unavailable");
        return;
    }
    char path[FW_LOG_PATH_SIZE];
    if(!fw_store_log_path(a->store.storage, path))
        say(a, "error: no unused log filename");
    else if(fw_store_create(a->log, path))
        say(a, path);
    else
        say(a, "error: cannot create session log");
}

static bool board_idle(App* a, uint32_t now) {
    return a->board_ready && !a->board_info.pending && !fw_discovery_active(&a->discovery) &&
           !fw_traffic_active(&a->traffic) && !fw_auto_active(&a->automation) &&
           !fw_batch_active(&a->batch) &&
           fw_menu_status_operation(&a->menu_status, &a->recorder, now) == FwMenuIdle;
}

/* Only an explicit loader launch enables these controls. All require idle Home. */
static void hil_command(App* a, const char* option) {
    if(a->menu.page != FwMenuHome || a->exit_requested || storage_file_is_open(a->log) ||
       !board_idle(a, furi_get_tick()) || furi_message_queue_get_count(a->input)) {
        say(a, "error: HIL requires idle Home");
        return;
    }
    if(!option) {
        char text[FW_HIL_BODY_SIZE + 1];
        fw_hil_health(text, FW_BUILD_GIT, FW_BUILD_STATE, furi_get_tick(), memmgr_get_free_heap());
        say(a, text);
        return;
    }
    if(!strcmp(option, "63") || !strcmp(option, "65")) {
        /* The two CRLFs and prompt account for six bytes of the reply. */
        char payload[65 - 6 + 1];
        memset(payload, 'X', sizeof(payload));
        payload[(!strcmp(option, "63") ? 63 : 65) - 6] = 0;
        say(a, payload);
        return;
    }
    if(strcmp(option, "exit")) {
        sd_help(a);
        return;
    }

    /* Exercise the same Home -> Back path and normal shutdown as the user.
     * Never turn a bench exit into cancellation of a job. */
    MenuInput back = {.key = InputKeyBack};
    if(furi_message_queue_put(a->input, &back, 0) != FuriStatusOk) {
        say(a, "error: HIL exit requires idle Home");
        return;
    }
    a->hil_exit_queued = true;
    say(a, "HIL Back");
}

static void sd_command(App* a, char* command) {
    char* words[5];
    unsigned argc = 0;
    char* p = command;
    while(p && argc < 5) {
        words[argc++] = p;
        char* space = strchr(p, ' ');
        if(space) {
            *space = 0;
            p = space + 1;
        } else
            p = NULL;
    }
    if(p) {
        say(a, "error: too many arguments");
        return;
    }
    if(a->hil && (argc == 2 || argc == 3) && !strcmp(words[1], "hil")) {
        hil_command(a, argc == 3 ? words[2] : NULL);
    } else if(argc == 1 || (argc == 2 && (!strcmp(words[1], "help") || !strcmp(words[1], "--help")))) {
        sd_help(a);
    } else if(argc == 2 && !strcmp(words[1], "status"))
        sd_status(a);
    else if(argc == 2 && !strcmp(words[1], "stop")) {
        if(fw_traffic_active(&a->traffic))
            fw_traffic_stop(&a->traffic);
        else if(fw_recorder_active(&a->recorder))
            fw_recorder_stop(&a->recorder, false);
        else
            say(a, "No SD recording active");
    } else if(argc == 2 && !strcmp(words[1], "info")) {
        uint64_t total, free_space;
        if(storage_common_fs_info(a->store.storage, "/ext", &total, &free_space) == FSE_OK) {
            char text[128];
            snprintf(
                text,
                sizeof(text),
                "SD total=%llu free=%llu bytes",
                (unsigned long long)total,
                (unsigned long long)free_space);
            say(a, text);
        } else
            say(a, "error: SD unavailable");
    } else if(argc == 2 && !strcmp(words[1], "ls")) {
        if(fw_recorder_active(&a->recorder) || fw_traffic_active(&a->traffic))
            say(a, "error: list files after recording finishes");
        else
            sd_list(a);
    } else if(argc == 3 && !strcmp(words[1], "epoch")) {
        uint32_t epoch = 0;
        bool automatic = !strcmp(words[2], "auto");
        if(fw_recorder_active(&a->recorder) || fw_traffic_active(&a->traffic) ||
           (!automatic && !fw_number(words[2], FW_EPOCH_MAX, &epoch))) {
            say(a, "error: set epoch while idle: auto or 0..4102444800");
        } else {
            a->epoch = epoch;
            a->elapsed_only = !automatic && !epoch;
            a->epoch_set_at = furi_get_tick();
            say(a,
                automatic ? "UTC from Flipper RTC in Europe/Vilnius (default)" :
                epoch     ? "UTC anchor set from supplied Unix seconds" :
                            "Elapsed-only timestamps; filenames mark utc-unset");
        }
    } else if(argc == 3 && !strcmp(words[1], "log")) {
        if(!strcmp(words[2], "on")) {
            if(fw_recorder_active(&a->recorder) || fw_traffic_active(&a->traffic))
                say(a, "error: enable logging before recording");
            else
                log_enable(a);
        } else if(!strcmp(words[2], "off")) {
            if(storage_file_is_open(a->log)) {
                if(!storage_file_sync(a->log)) say(a, "error: log sync failed");
                storage_file_close(a->log);
            }
            say(a, "Session logging disabled");
        } else
            sd_help(a);
    } else if((argc == 3 || argc == 4) && !strcmp(words[1], "capture")) {
        uint32_t seconds;
        if(fw_recorder_active(&a->recorder) || fw_traffic_active(&a->traffic) ||
           fw_discovery_active(&a->discovery) || !a->board_ready) {
            say(a, "error: wait for board prompt or stop its current job first");
            return;
        }
        if(!fw_number(words[2], 600, &seconds) || !seconds ||
           (argc == 4 && !fw_filename(words[3]))) {
            say(a,
                "error: use sd capture 1..600 [name.pcapng|name.pcap]; name letters/digits/_/- "
                "only");
            return;
        }
        uint32_t now = furi_get_tick();
        uint32_t epoch;
        if(!capture_epoch(a, now, &epoch)) {
            say(a,
                "error: RTC invalid/ambiguous or UTC anchor expired; fix clock or set sd epoch");
            return;
        }
        const FwAp* ap = a->discovery.target_valid ? &a->discovery.selected : NULL;
        if(!fw_recorder_start(&a->recorder, seconds, epoch, now)) {
            say(a, "error: recorder unavailable");
            return;
        }
        a->traffic.phase = FwTrafficIdle;
        a->store.name[0] = 0;
        /* The next terminal command can reuse input_line during preflight. */
        strcpy(a->requested_name, argc == 4 ? words[3] : "");
        a->recorder.prepare = terminal_prepare;
        if(ap && !fw_recorder_expect_target(&a->recorder, ap->mac, ap->channel, false)) {
            fw_recorder_init(&a->recorder, a->recorder.io);
            say(a, "error: invalid cached target");
        }
    } else
        sd_help(a);
}

static void terminal_command(App* a, char* command) {
    if(a->board_info.pending) {
        say(a, "Board version query in progress; retry shortly");
        output(a, "> ");
        return;
    }
    output(a, "\r\n");
    log_bytes(a, (const uint8_t*)"> ", 2);
    log_bytes(a, (const uint8_t*)command, strlen(command));
    log_bytes(a, (const uint8_t*)"\r\n", 2);
    FwBatchCommand batch_command = fw_batch_command(&a->batch, command);
    if(batch_command != FwBatchCommandPass) {
        if(batch_command == FwBatchCommandStop)
            fw_batch_stop(&a->batch, furi_get_tick());
        else if(batch_command == FwBatchCommandLocal)
            sd_command(a, command);
        else if(batch_command == FwBatchCommandBusy)
            say(a, "error: Batch owns UART; stop cancels the whole queue");
        output(a, "> ");
        return;
    }
    if(fw_auto_active(&a->automation)) {
        if(!strcmp(command, "stop") || !strcmp(command, "capture stop") ||
           !strcmp(command, "sd stop"))
            fw_auto_stop(&a->automation, furi_get_tick());
        else if(
            !strcmp(command, "sd") || !strcmp(command, "sd help") ||
            !strcmp(command, "sd --help") || !strcmp(command, "sd status") ||
            !strcmp(command, "sd info"))
            sd_command(a, command);
        else if(*command)
            say(a, "error: Auto owns UART; stop or sd stop cancels the entire run");
        output(a, "> ");
        return;
    }
    if(!strcmp(command, "sd") || !strncmp(command, "sd ", 3)) {
        bool active = fw_recorder_active(&a->recorder);
        sd_command(a, command);
        if(active || !fw_recorder_pending(&a->recorder)) output(a, "> ");
        return;
    }
    if(fw_traffic_active(&a->traffic)) {
        if(!strcmp(command, "stop") || !strcmp(command, "capture stop"))
            fw_traffic_stop(&a->traffic);
        else if(*command)
            say(a, "error: traffic workflow owns UART; stop or sd stop cancels all retries");
        output(a, "> ");
        return;
    }
    if(fw_discovery_active(&a->discovery)) {
        if(!strcmp(command, "stop"))
            fw_discovery_cancel(&a->discovery, furi_get_tick());
        else if(*command)
            say(a, "error: Flipper menu owns the UART; Back or stop cancels it");
        output(a, "> ");
        return;
    }
    if(!fw_command(command)) {
        say(a, "error: board commands are limited to 63 printable characters");
        output(a, "> ");
        return;
    }
    if(fw_recorder_active(&a->recorder)) {
        if(!*command) {
            output(a, "> ");
            return;
        }
        if(!strcmp(command, "reset") || !strcmp(command, "capture discard")) {
            fw_recorder_abort(
                &a->recorder, "Recording aborted by terminal command; partial retained");
            a->reset_after_abort = !strcmp(command, "reset");
        } else if(!fw_recorder_command(&a->recorder, command)) {
            say(a, "error: command conflicts with SD recording or pending command; use sd stop");
        }
        output(a, "> ");
    } else {
        /* Terminal mutations can replace the board's scan/target/client tables. */
        if(*command && strcmp(command, "help") && strcmp(command, "show") &&
           strcmp(command, "status") && strcmp(command, "version"))
            fw_discovery_invalidate(&a->discovery);
        board_send(a, command);
    }
}

static void usb_input(App* a, const uint8_t* bytes, size_t size) {
    for(size_t i = 0; i < size && !a->hil_exit_queued; ++i) {
        uint8_t c = bytes[i];
        if(c == '\n' && a->last_cr) {
            a->last_cr = false;
            continue;
        }
        a->last_cr = c == '\r';
        if(c == '\r' || c == '\n') {
            if(a->input_invalid) {
                say(a, "error: invalid or overlong command");
                output(a, "> ");
            } else {
                a->input_line[a->input_used] = 0;
                terminal_command(a, a->input_line);
            }
            a->input_used = 0;
            a->input_invalid = false;
        } else if(c == 3) {
            a->input_used = 0;
            a->input_invalid = false;
            if(fw_batch_active(&a->batch))
                fw_batch_stop(&a->batch, furi_get_tick());
            else if(fw_auto_active(&a->automation))
                fw_auto_stop(&a->automation, furi_get_tick());
            else if(fw_traffic_active(&a->traffic))
                fw_traffic_stop(&a->traffic);
            else if(fw_recorder_active(&a->recorder))
                fw_recorder_stop(&a->recorder, true);
            else if(fw_discovery_active(&a->discovery))
                fw_discovery_cancel(&a->discovery, furi_get_tick());
            else if(!a->board_info.pending)
                board_send(a, "stop");
        } else if(c == 8 || c == 127) {
            if(a->input_used && !a->input_invalid) --a->input_used;
        } else if(c < 32 || c > 126 || a->input_used >= sizeof(a->input_line) - 1) {
            a->input_invalid = true;
        } else if(!a->input_invalid)
            a->input_line[a->input_used++] = (char)c;
    }
}

static void usb_session_reset(App* a) {
    if(atomic_exchange(&a->usb_reset, false)) {
        a->input_used = 0;
        a->input_invalid = a->last_cr = false;
        a->usb_zlp_pending = false;
        a->usb_lost = false;
        furi_stream_buffer_reset(a->usb_tx);
        if(atomic_load(&a->usb_ready)) {
            output(a, "\r\nFZ WiFi Companion " FW_VERSION " - use sd help or help\r\n");
            if(fw_batch_active(&a->batch)) {
                say(a, "Batch running; stop or sd stop cancels the whole queue");
                sd_status(a);
                output(a, "> ");
            } else if(fw_auto_active(&a->automation)) {
                say(a, "Auto running; stop or sd stop cancels the entire run");
                sd_status(a);
                output(a, "> ");
            } else if(fw_traffic_active(&a->traffic)) {
                say(a, "Traffic workflow active; stop or sd stop cancels capture and retries");
                sd_status(a);
                output(a, "> ");
            } else if(fw_recorder_active(&a->recorder)) {
                sd_status(a);
                output(a, "> ");
            } else if(fw_discovery_active(&a->discovery)) {
                say(a, "Flipper menu operation in progress; use Back or stop to cancel");
            } else if(a->board_ready) {
                /* Reconnecting must not insert commands into an unfinished transaction. */
                board_send(a, "");
            }
        }
    }
}

/* True while the host still has bytes or a transfer terminator outstanding. */
static bool usb_transmit(App* a) {
    if(!atomic_load(&a->usb_ready)) return false;
    if(atomic_load(&a->usb_busy)) return true;
    size_t size = furi_stream_buffer_receive(a->usb_tx, a->usb_packet, sizeof(a->usb_packet), 0);
    /* A full packet leaves the host read open. Once it completes, send queued
     * data if available, otherwise terminate the transfer with one ZLP. */
    if(size || a->usb_zlp_pending) {
        bool send = false;
        FURI_CRITICAL_ENTER();
        if(atomic_load(&a->usb_ready) && !atomic_load(&a->usb_busy)) {
            atomic_store(&a->usb_busy, true);
            send = true;
        }
        FURI_CRITICAL_EXIT();
        if(!send) return false;
        a->usb_zlp_pending = size == sizeof(a->usb_packet);
        furi_hal_cdc_send(0, a->usb_packet, (uint16_t)size);
        return true;
    }
    if(a->usb_lost) {
        a->usb_lost = false;
        say(a, "Terminal output overflowed; SD recording status is independent");
        return true;
    }
    return false;
}

static void usb_poll(App* a) {
    usb_session_reset(a);
    if(!a->exit_requested) {
        uint8_t bytes[64];
        int32_t count = furi_hal_cdc_receive(0, bytes, sizeof(bytes));
        if(count > 0 && atomic_load(&a->usb_ready)) usb_input(a, bytes, (size_t)count);
    }
    usb_transmit(a);
}

/* Fit unexpected long status/error strings to the physical display. */
static void draw_text(Canvas* canvas, int y, const char* text) {
    char fitted[64];
    snprintf(fitted, sizeof(fitted), "%.63s", text);
    size_t length = strlen(fitted);
    if(canvas_string_width(canvas, fitted) > 124) {
        while(length > 3 && canvas_string_width(canvas, fitted) > 124) {
            --length;
            memcpy(fitted + length - 3, "...", 4);
        }
    }
    canvas_draw_str(canvas, 2, y, fitted);
}
static void draw(Canvas* canvas, void* context) {
    App* a = context;
    FwMenuView screen;
    furi_mutex_acquire(a->screen_lock, FuriWaitForever);
    screen = a->screen;
    furi_mutex_release(a->screen_lock);
    canvas_clear(canvas);
    if(screen.about_visible) {
        fw_about_draw(canvas, screen.about_frame);
        goto footer;
    }
    canvas_set_font(canvas, FontPrimary);
    draw_text(canvas, 10, screen.title);
    canvas_set_font(canvas, FontSecondary);
    for(unsigned i = 0; i < 4; ++i) {
        /* Keep row descenders and highlights above the 12-pixel footer. */
        unsigned y = 19 + i * 10;
        if(screen.highlight == (int)i) {
            canvas_draw_box(canvas, 0, y - 8, screen.scroll_total ? 124 : 128, 10);
            canvas_invert_color(canvas);
        }
        if(screen.ap_list && (screen.ap_rows & (1u << i))) {
            if(screen.lines[i][0]) {
                /* Only the focused name moves; channel and RSSI stay visible. */
                bool checkbox = (screen.checkbox_rows & (1u << i)) != 0;
                if(checkbox) {
                    canvas_draw_frame(canvas, 2, y - 7, 7, 7);
                    if(screen.checked_rows & (1u << i)) canvas_draw_box(canvas, 4, y - 5, 3, 3);
                }
                fw_scroll_text_draw(
                    canvas,
                    checkbox ? 12 : 2,
                    y,
                    checkbox ? 70 : 80,
                    screen.lines[i],
                    sizeof(screen.lines[i]),
                    screen.highlight == (int)i ? screen.text_scroll : 0);
                char number[8];
                snprintf(number, sizeof(number), "%u", screen.ap_channels[i]);
                canvas_draw_str_aligned(canvas, 96, y, AlignRight, AlignBottom, number);
                snprintf(number, sizeof(number), "%d", screen.ap_rssi[i]);
                canvas_draw_str_aligned(canvas, 125, y, AlignRight, AlignBottom, number);
            }
        } else if(screen.scroll_rows & (1u << i)) {
            fw_scroll_text_draw(
                canvas,
                2,
                y,
                screen.scroll_total ? 120 : 124,
                screen.lines[i],
                sizeof(screen.lines[i]),
                screen.text_scroll);
        } else {
            draw_text(canvas, (int)y, screen.lines[i]);
        }
        if(screen.highlight == (int)i) canvas_invert_color(canvas);
    }
    if(screen.eapol_visible) {
        for(unsigned i = 0; i < 4; ++i) {
            unsigned x = 3 + 31 * i;
            char label[3] = {'M', (char)('1' + i), 0};
            canvas_draw_frame(canvas, x, 24, 8, 8);
            if(screen.eapol_mask & (1u << i)) canvas_draw_box(canvas, x + 2, 26, 4, 4);
            canvas_draw_str(canvas, x + 10, 32, label);
        }
    }
    if(screen.scroll_total > 4)
        elements_scrollbar_pos(canvas, 125, 12, 39, screen.scroll_position, screen.scroll_total);
    if(screen.progress_visible) {
        /* Traffic reserves row 2 for the bar, keeping M1-M4 and the bottom status clear. */
        unsigned y = screen.eapol_visible ? 35 : 45;
        canvas_draw_frame(canvas, 2, y, 124, 5);
        unsigned width = 120u * screen.progress_percent / 100u;
        if(width) canvas_draw_box(canvas, 4, y + 1, width, 3);
    } else if(screen.activity_visible) {
        canvas_draw_frame(canvas, 2, 45, 124, 5);
        canvas_draw_box(canvas, 4 + screen.activity_position, 46, 24, 3);
    }
footer:
    fw_footer_draw(canvas, screen.left, screen.center, screen.right);
    furi_mutex_acquire(a->screen_lock, FuriWaitForever);
    a->shown = screen.bindings;
    furi_mutex_release(a->screen_lock);
}
static void input(InputEvent* event, void* context) {
    App* a = context;
    if(event->type == InputTypeShort ||
       (event->type == InputTypeRepeat &&
        (event->key == InputKeyUp || event->key == InputKeyDown))) {
        furi_mutex_acquire(a->screen_lock, FuriWaitForever);
        MenuInput press = {.key = event->key, .shown = a->shown};
        furi_mutex_release(a->screen_lock);
        furi_message_queue_put(a->input, &press, 0);
    }
}
static void menu_runtime(App* a, uint32_t now) {
    if(a->exit_requested) a->menu.page = FwMenuExiting;
    a->menu.board_info_pending = a->board_info.pending;
    if(a->menu.page == FwMenuBatchRun) {
        a->menu.operation = fw_batch_menu_operation(&a->batch);
        a->menu.batch_count = a->batch.count;
    } else if(a->menu.page == FwMenuAutoRun)
        a->menu.operation = fw_auto_menu_operation(&a->automation);
    else if(a->menu.page == FwMenuTrafficRun)
        a->menu.operation = fw_traffic_menu_operation(&a->traffic);
    else if(a->menu.page == FwMenuStatus)
        a->menu.operation = fw_menu_status_operation(&a->menu_status, &a->recorder, now);
}
static void menu_input(App* a, const MenuInput* event, uint32_t now) {
    menu_runtime(a, now);
    FwMenuKey key;
    switch(event->key) {
    case InputKeyUp:
        key = FwKeyUp;
        break;
    case InputKeyDown:
        key = FwKeyDown;
        break;
    case InputKeyOk:
        key = FwKeyOk;
        break;
    case InputKeyRight:
        key = FwKeyRight;
        break;
    case InputKeyLeft:
        key = FwKeyLeft;
        break;
    case InputKeyBack:
        key = FwKeyBack;
        break;
    default:
        return;
    }
    FwMenuAction action = fw_menu_key_shown(&a->menu, &a->discovery, key, &event->shown);
    if(action == FwMenuNone) return;
    if(action == FwMenuBoardInfo) {
        bool idle = !a->input_used && !a->input_invalid && board_idle(a, now);
        fw_board_info_request(&a->board_info, now, idle, board_send, a);
        return;
    }
    if(a->board_info.pending && action != FwMenuExit) {
        fw_menu_message(&a->menu, "Board version query in progress.");
        return;
    }
    if(action == FwMenuBatchStop) {
        fw_batch_stop(&a->batch, now);
        return;
    }
    if(action == FwMenuAutoStop) {
        fw_auto_stop(&a->automation, now);
        return;
    }
    if(action == FwMenuTrafficStop) {
        fw_traffic_stop(&a->traffic);
        return;
    }
    if(action == FwMenuCancel) {
        fw_discovery_cancel(&a->discovery, now);
        return;
    }
    if(action == FwMenuExit) {
        a->exit_requested = true;
        a->exit_at = now;
        fw_batch_stop(&a->batch, now);
        if(fw_recorder_active(&a->recorder)) fw_recorder_stop(&a->recorder, true);
        return;
    }
    if(action == FwMenuStop) {
        fw_menu_status_stop(&a->menu_status);
        if(fw_recorder_active(&a->recorder))
            fw_recorder_stop(&a->recorder, true);
        else
            board_send(a, "stop");
        return;
    }
    if(fw_recorder_active(&a->recorder)) {
        fw_menu_message(&a->menu, "SD recording active. Stop it first.");
        return;
    }
    if(!a->board_ready || a->input_used || a->input_invalid) {
        fw_menu_message(
            &a->menu,
            a->input_used || a->input_invalid ? "Finish terminal input first." :
                                                "Wait for the board prompt.");
        return;
    }
    if(action == FwMenuAutoStart) {
        uint32_t epoch;
        if(!capture_epoch(a, now, &epoch)) {
            fw_menu_message(&a->menu, "Clock invalid/ambiguous. Fix RTC or sd epoch.");
            return;
        }
        if(fw_auto_start(&a->automation, epoch, now, a->board_ready) ||
           a->automation.phase == FwAutoError)
            a->menu.page = FwMenuAutoRun;
        else
            fw_menu_message(&a->menu, "Select an AP and wait for the board.");
        return;
    }
    if(action == FwMenuBatchStart) {
        uint32_t epoch;
        if(!capture_epoch(a, now, &epoch)) {
            fw_menu_message(&a->menu, "Clock invalid/ambiguous. Fix RTC or sd epoch.");
            return;
        }
        if(fw_batch_start(
               &a->batch,
               a->menu.batch_selection,
               a->menu.batch_generation,
               fw_menu_batch_ap_limit(&a->menu),
               fw_menu_batch_limit(&a->menu),
               epoch,
               now,
               a->board_ready) ||
           a->batch.phase == FwBatchError) {
            a->menu.page = FwMenuBatchRun;
            a->menu.batch_result = 0;
        } else
            fw_menu_message(&a->menu, "AP list changed. Select batch again.");
        return;
    }
    if(action == FwMenuTrafficStart) {
        if(!a->discovery.target_valid ||
           (a->menu.traffic_deauth && !fw_menu_traffic_client_valid(&a->menu, &a->discovery))) {
            fw_menu_message(&a->menu, "Target/client changed. Select again.");
            return;
        }
        uint32_t epoch;
        if(!capture_epoch(a, now, &epoch)) {
            fw_menu_message(&a->menu, "Clock invalid/ambiguous. Fix RTC or sd epoch.");
            return;
        }
        bool started = fw_traffic_start(
            &a->traffic,
            a->discovery.selected.mac,
            a->discovery.selected.channel,
            a->menu.traffic_deauth ? a->menu.traffic_client : NULL,
            fw_menu_seconds(&a->menu),
            epoch,
            now);
        if(started || a->traffic.phase == FwTrafficError)
            a->menu.page = FwMenuTrafficRun;
        else
            fw_menu_message(&a->menu, "Could not start traffic capture");
        return;
    }
    FwDiscoverAction job = action == FwMenuScan   ? FwDiscoverScan :
                           action == FwMenuSelect ? FwDiscoverSelect :
                                                    FwDiscoverClients;
    bool started = action == FwMenuScan ?
                       fw_discovery_scan(&a->discovery, a->menu.scan_active, now) :
                       fw_discovery_start(&a->discovery, job, a->menu.ap, now);
    if(started)
        fw_menu_started(&a->menu);
    else
        fw_menu_message(&a->menu, "Selection expired. Scan and select again.");
}
static void screen_update(App* a, uint32_t now) {
    fw_board_info_tick(&a->board_info, now);
    menu_runtime(a, now);
    FwMenuView screen;
    fw_menu_view(&a->menu, &a->discovery, now, &screen);
    if(a->menu.page == FwMenuAbout && a->menu.about_page)
        fw_about_info_view(a->menu.about_page, &a->board_info, &screen);
    if(a->menu.page == FwMenuTrafficRun) fw_traffic_view(&a->traffic, a->store.name, now, &screen);
    if(a->menu.page == FwMenuAutoRun) fw_auto_view(&a->automation, now, &screen);
    if(a->menu.page == FwMenuBatchRun || a->menu.page == FwMenuBatchResults ||
       a->menu.page == FwMenuBatchDetail)
        fw_batch_view(&a->batch, &a->menu, now, &screen);
    if(a->menu.page == FwMenuStatus) {
        snprintf(
            screen.lines[0],
            sizeof(screen.lines[0]),
            "%s | USB %s",
            fw_recorder_pending(&a->recorder) ? "Checking" :
            fw_recorder_active(&a->recorder)  ? "Recording" :
                                                "Terminal",
            atomic_load(&a->usb_ready) ? "on" : "off");
        fw_menu_filename(&screen, 1, a->store.name);
        snprintf(
            screen.lines[2],
            sizeof(screen.lines[2]),
            "%lu packets %lu B",
            (unsigned long)(a->traffic.phase != FwTrafficIdle ? a->traffic.join.records :
                                                                a->recorder.pcap.records),
            (unsigned long)(a->traffic.phase != FwTrafficIdle ? a->traffic.join.bytes :
                                                                a->recorder.pcap.bytes));
        if(a->recorder.phase == FwReject)
            strcpy(screen.lines[3], "Waiting for prompt");
        else if(a->menu.operation == FwMenuStopping)
            strcpy(screen.lines[3], "Stopping / saving...");
        else if(a->recorder.phase == FwFailed)
            strcpy(screen.lines[3], "Recording failed");
    }
    fw_menu_scroll(&screen, &a->screen, now, &a->text_started_at);
    furi_mutex_acquire(a->screen_lock, FuriWaitForever);
    a->screen = screen;
    furi_mutex_release(a->screen_lock);
}

static void board_receive(App* a, const uint8_t* bytes, size_t size) {
    if(!fw_recorder_active(&a->recorder)) {
        output_bytes(a, bytes, size);
        log_bytes(a, bytes, size);
    }
    fw_lines_feed(&a->lines, bytes, size, a, board_line, board_prompt, board_overflow);
}

static void board_sync(App* a) {
    /* Bound the initial CR exchange before processing any terminal commands. */
    uint8_t bytes[64];
    size_t used = 0;
    uint32_t started = furi_get_tick();
    board_send(a, "");
    while(used < sizeof(bytes)) {
        uint32_t elapsed = furi_get_tick() - started;
        if(elapsed >= 50) break;
        size_t n = furi_stream_buffer_receive(
            a->uart_rx, bytes + used, sizeof(bytes) - used, 50 - elapsed);
        if(!n) break;
        used += n;
        if(used >= 2 && bytes[used - 2] == '>' && bytes[used - 1] == ' ') break;
    }
    if(used) {
        size_t skip = fw_startup_skip(bytes, used);
        board_receive(a, bytes + skip, used - skip);
    }
}

int32_t fz_wifi_companion_app(void* context) {
    App* a = calloc(1, sizeof(App));
    if(!a) return -1;
    a->hil = context && !strcmp(context, "--hil");
    a->no_usb = context && !strcmp(context, "--no-usb");
    a->uart_rx = furi_stream_buffer_alloc(UartRxCapacity, 1);
    /* Terminal output is best effort; SD capture retains the full UART queue. */
    a->usb_tx = furi_stream_buffer_alloc(UsbTxCapacity, 1);
    a->input = furi_message_queue_alloc(8, sizeof(MenuInput));
    a->screen_lock = furi_mutex_alloc(FuriMutexTypeNormal);
    Storage* storage = furi_record_open(RECORD_STORAGE);
    fw_store_init(&a->store, storage, &a->save_scratch);
    a->log = storage_file_alloc(storage);
    fw_auto_report_init(&a->auto_report, storage, &a->save_scratch);
    fw_batch_report_init(&a->batch_report, storage, &a->save_scratch);
    fw_recorder_init(
        &a->recorder, (FwRecorderIo){a, board_send, sink_write, sink_finish, sink_abandon, say});
    fw_traffic_init(
        &a->traffic,
        &a->recorder,
        (FwTrafficIo){a, traffic_open, traffic_write, traffic_finish, store_abandon, say});
    fw_discovery_init(&a->discovery, (FwDiscoverIo){a, board_send});
    fw_auto_init(
        &a->automation,
        &a->discovery,
        &a->traffic,
        (FwAutoIo){a, auto_begin, auto_checkpoint, auto_filename});
    fw_batch_init(
        &a->batch,
        &a->automation,
        (FwBatchIo){a, batch_begin, batch_checkpoint, batch_ap_report, board_send});
    a->text_started_at = furi_get_tick();
    screen_update(a, a->text_started_at);
    Gui* gui = furi_record_open(RECORD_GUI);
    ViewPort* view = view_port_alloc();
    view_port_draw_callback_set(view, draw, a);
    view_port_input_callback_set(view, input, a);
    gui_add_view_port(gui, view, GuiLayerFullscreen);
    Expansion* expansion = furi_record_open(RECORD_EXPANSION);
    expansion_disable(expansion);
    CliVcp* cli = furi_record_open(RECORD_CLI_VCP);
    FuriHalUsbInterface* saved_usb = NULL;
    a->serial = furi_hal_serial_control_acquire(FuriHalSerialIdUsart);
    bool usb_configured = a->serial && !a->no_usb && fw_usb_acquire(cli, &saved_usb);
    bool app_ready = a->serial && (a->no_usb || usb_configured);
    if(!app_ready) {
        furi_mutex_acquire(a->screen_lock, FuriWaitForever);
        a->menu.page = FwMenuStartupError;
        fw_menu_view(&a->menu, &a->discovery, 0, &a->screen);
        furi_mutex_release(a->screen_lock);
        view_port_update(view);
        MenuInput event;
        do {
            furi_message_queue_get(a->input, &event, FuriWaitForever);
        } while(fw_menu_key_shown(
                    &a->menu,
                    &a->discovery,
                    event.key == InputKeyBack ? FwKeyBack :
                    event.key == InputKeyOk   ? FwKeyOk :
                                                FwKeyUp,
                    &event.shown) != FwMenuExit);
    } else {
        furi_hal_serial_init(a->serial, 115200);
        furi_hal_serial_async_rx_start(a->serial, uart_callback, a, true);
        if(usb_configured) {
            FURI_CRITICAL_ENTER();
            fw_usb_callbacks_set(&usb_callbacks, a);
            atomic_store(
                &a->usb_ready, (furi_hal_cdc_get_ctrl_line_state(0) & CdcCtrlLineDTR) != 0);
            FURI_CRITICAL_EXIT();
            atomic_store(&a->usb_reset, true);
            usb_session_reset(a);
        }
        board_sync(a);
        uint32_t screen_at = 0, progress_at = furi_get_tick();
        FwPhase previous = FwIdle;
        while(true) {
            uint32_t now = furi_get_tick();
            fw_board_info_tick(&a->board_info, now);
            MenuInput event;
            while(furi_message_queue_get(a->input, &event, 0) == FuriStatusOk) {
                if(!a->exit_requested) menu_input(a, &event, now);
                screen_at = now - 250;
            }
            if(a->exit_requested && !fw_recorder_active(&a->recorder) &&
               !fw_batch_active(&a->batch))
                break;
            if(a->exit_requested && now - a->exit_at > 10000)
                fw_recorder_abort(&a->recorder, "error: exit drain timed out; partial retained");
            if(atomic_exchange(&a->uart_lost, false)) {
                a->board_info = (FwBoardInfo){.state = FwInfoInvalid};
                fw_batch_fault(&a->batch, "UART bytes lost", now);
                fw_auto_fault(&a->automation, "UART bytes lost", now);
                fw_recorder_abort(&a->recorder, "error: UART bytes lost; partial retained");
                fw_traffic_fault(&a->traffic, "UART bytes lost; retries cancelled");
                fw_discovery_fault(&a->discovery, "UART data lost; retry scan", now);
                fw_discovery_invalidate(&a->discovery);
                uint8_t discard[256];
                size_t drop = UartRxCapacity, drained;
                while(
                    drop &&
                    (drained = furi_stream_buffer_receive(
                         a->uart_rx, discard, drop < sizeof(discard) ? drop : sizeof(discard), 0)))
                    drop -= drained;
                a->lines.overflow = true;
                a->lines.used = 0;
            }
            uint8_t buffer[256];
            size_t budget = 4096, size;
            while(
                budget &&
                (size = furi_stream_buffer_receive(
                     a->uart_rx, buffer, budget < sizeof(buffer) ? budget : sizeof(buffer), 0))) {
                board_receive(a, buffer, size);
                budget -= size;
            }
            if(usb_configured) usb_poll(a);
            /* Input/fault callbacks may have started a deadline since this loop began. */
            now = furi_get_tick();
            bool batch_owns = fw_batch_active(&a->batch);
            fw_batch_tick(&a->batch, now, a->board_ready);
            fw_traffic_tick(&a->traffic, now, a->board_ready);
            fw_recorder_tick(&a->recorder, now);
            fw_discovery_tick(&a->discovery, now);
            if(!batch_owns) fw_auto_tick(&a->automation, now, a->board_ready);
            if(!fw_batch_active(&a->batch) && a->discovery.result != FwDiscoverNone) {
                fw_menu_result(&a->menu, &a->discovery);
                a->text_started_at = now;
                screen_at = now - 250;
            }
            if(a->reset_after_abort && !fw_recorder_active(&a->recorder)) {
                a->reset_after_abort = false;
                board_send(a, "reset");
            }
            if(a->recorder.phase != previous) {
                if(previous == FwStart && a->recorder.prepare && a->recorder.info.id &&
                   (a->recorder.phase == FwRead || a->recorder.phase == FwUser ||
                    a->recorder.phase == FwStop)) {
                    say(a, a->store.path);
                    say(a,
                        a->recorder.info.epoch ?
                            "Recording with UTC timestamps" :
                            "Recording with elapsed-only timestamps (sd epoch sets UTC)");
                    output(a, "> ");
                    progress_at = now;
                } else if(a->recorder.phase == FwDone || a->recorder.phase == FwFailed) {
                    sd_status(a);
                    output(a, "> ");
                }
                previous = a->recorder.phase;
            }
            if(fw_recorder_active(&a->recorder) && !fw_recorder_pending(&a->recorder) &&
               now - progress_at >= 5000) {
                sd_status(a);
                progress_at = now;
            }
            if(now - screen_at >= 250) {
                screen_update(a, now);
                view_port_update(view);
                screen_at = now;
            }
            furi_delay_ms(2);
        }
        /* Back may be processed before an earlier packet or our acknowledgement
         * completes. Drain TX only, while callbacks are still installed. */
        if(a->hil_exit_queued) {
            uint32_t started = furi_get_tick();
            while(furi_get_tick() - started < 500 && !atomic_load(&a->usb_reset) &&
                  usb_transmit(a))
                furi_delay_ms(1);
        }
        /* Release UART-owned jobs on exit, including manually started board jobs. */
        board_send(a, "stop");
        board_send(a, "capture discard");
        furi_hal_serial_tx_wait_complete(a->serial);
        if(usb_configured) fw_usb_callbacks_set(NULL, NULL);
        furi_hal_serial_async_rx_stop(a->serial);
        furi_hal_serial_deinit(a->serial);
    }
    if(a->serial) furi_hal_serial_control_release(a->serial);
    if(usb_configured) fw_usb_release(cli, saved_usb);
    expansion_enable(expansion);
    furi_record_close(RECORD_EXPANSION);
    furi_record_close(RECORD_CLI_VCP);
    view_port_enabled_set(view, false);
    gui_remove_view_port(gui, view);
    view_port_free(view);
    furi_record_close(RECORD_GUI);
    fw_store_close(&a->store);
    fw_auto_report_close(&a->auto_report);
    fw_batch_report_close(&a->batch_report);
    storage_file_free(a->batch_report.text);
    storage_file_free(a->batch_report.json);
    storage_file_free(a->auto_report.text);
    storage_file_free(a->auto_report.json);
    storage_file_free(a->store.file);
    if(storage_file_is_open(a->log)) {
        storage_file_sync(a->log);
        storage_file_close(a->log);
    }
    storage_file_free(a->log);
    furi_record_close(RECORD_STORAGE);
    furi_stream_buffer_free(a->uart_rx);
    furi_stream_buffer_free(a->usb_tx);
    furi_message_queue_free(a->input);
    furi_mutex_free(a->screen_lock);
    free(a);
    return 0;
}
