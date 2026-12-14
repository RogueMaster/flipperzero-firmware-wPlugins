#include "tracker.h"
#include <furi.h>
#include <furi_hal_rtc.h>
#include <notification/notification_messages.h>
#include <stdio.h>
#include <string.h>
#include <storage/storage.h>

#define SIGNAL_DIRECTORY EXT_PATH("apps_data/wildboar_link")
static const unsigned gaps[] = {0, 2, 5, 10};

void signal_tracker_complete(SignalTracker* tracker, int16_t rssi) {
    const uint32_t now = furi_get_tick();
    const uint32_t elapsed =
        (uint64_t)(now - tracker->started) * 1000 / furi_kernel_get_tick_frequency();
    signal_history_push(&tracker->history, elapsed, rssi);
    tracker->completed = now;
    tracker->phase = SignalWaiting;
    tracker->immediate = false;
    tracker->exported = SignalUnexported;
    tracker->feedback_pending = rssi != SignalMissing && tracker->feedback;
}

bool signal_tracker_due(const SignalTracker* tracker) {
    unsigned delay_ms = 1000 * gaps[tracker->interval];
    if(!delay_ms && tracker->history.count &&
       signal_history_at(&tracker->history, tracker->history.count - 1).rssi == SignalMissing) {
        delay_ms = 1000;
    }
    return tracker->immediate ||
           furi_get_tick() - tracker->completed >= furi_ms_to_ticks(delay_ms);
}

static int graph_y(int rssi) {
    if(rssi > -20) rssi = -20;
    if(rssi < -100) rssi = -100;
    return 29 + (-20 - rssi) * 20 / 80;
}

void signal_tracker_draw(Canvas* canvas, const SignalTracker* tracker, bool connected) {
    const SignalHistory* history = &tracker->history;
    char line[40];
    const char* status = !connected ? "Link lost" : tracker->running ? "Running" : "Paused";
    canvas_clear(canvas);
    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 2, 9, tracker->ble ? "BLE Signal" : "Wi-Fi Signal");
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str(canvas, 87, 9, status);
    const SignalSample latest = history->count ? signal_history_at(history, history->count - 1) :
                                                 (SignalSample){0, SignalMissing};
    if(latest.rssi == SignalMissing) {
        snprintf(line, sizeof(line), "RSSI --   Gap %us", gaps[tracker->interval]);
    } else {
        snprintf(line, sizeof(line), "%d dBm   Gap %us", latest.rssi, gaps[tracker->interval]);
    }
    canvas_draw_str(canvas, 2, 18, line);
    const SignalStats stats = signal_history_stats(history);
    if(stats.valid) {
        snprintf(
            line,
            sizeof(line),
            "L%d H%d A%d P%d",
            stats.minimum,
            stats.maximum,
            stats.average,
            history->peak);
        canvas_draw_str(canvas, 2, 26, line);
    } else if(history->count && history->peak != SignalMissing) {
        snprintf(line, sizeof(line), "Peak %d dBm", history->peak);
        canvas_draw_str(canvas, 2, 26, line);
    }
    canvas_draw_str(canvas, 2, 35, "-20");
    canvas_draw_str(canvas, 2, 50, "-100");
    canvas_draw_line(canvas, 22, 50, 127, 50);
    int previous = SignalMissing;
    for(uint8_t i = 0; i < history->count; ++i) {
        const int rssi = signal_history_at(history, i).rssi;
        const int x = 127 - (history->count - 1 - i) * 104 / (SignalHistoryCapacity - 1);
        if(rssi != SignalMissing) {
            const int y = graph_y(rssi);
            if(previous == SignalMissing) {
                canvas_draw_dot(canvas, x, y);
            } else {
                const int prior_x = 127 - (history->count - i) * 104 / (SignalHistoryCapacity - 1);
                canvas_draw_line(canvas, prior_x, graph_y(previous), x, y);
            }
        }
        previous = rssi;
    }
    const char* feedback[] = {"mute", "tone", "vibe", "both"};
    if(tracker->running) {
        snprintf(line, sizeof(line), "OK: Pause  R: %s", feedback[tracker->feedback]);
    } else if(tracker->exported == SignalSaved) {
        snprintf(line, sizeof(line), "CSV saved  OK: Run");
    } else if(tracker->exported == SignalSaveFailed) {
        snprintf(line, sizeof(line), "CSV failed  L: Retry");
    } else {
        snprintf(line, sizeof(line), "OK: Run  Left: Save");
    }
    canvas_draw_str(canvas, 2, 61, line);
}

static const NotificationSequence signal_tone =
    {&message_note_c5, &message_delay_50, &message_sound_off, NULL};

static const NotificationSequence signal_tone_vibe = {
    &message_note_c5,
    &message_vibro_on,
    &message_delay_50,
    &message_sound_off,
    &message_vibro_off,
    NULL};

void signal_tracker_feedback(NotificationApp* notification, unsigned mode) {
    if(mode == 1)
        notification_message(notification, &signal_tone);
    else if(mode == 2)
        notification_message(notification, &sequence_single_vibro);
    else if(mode == 3)
        notification_message(notification, &signal_tone_vibe);
}

bool signal_tracker_export(const SignalTracker* tracker) {
    if(!tracker->history.count) return false;
    Storage* storage = furi_record_open(RECORD_STORAGE);
    const FS_Error directory = storage_common_mkdir(storage, SIGNAL_DIRECTORY);
    File* file = storage_file_alloc(storage);
    const unsigned long timestamp = furi_hal_rtc_get_timestamp();
    char path[sizeof(SIGNAL_DIRECTORY) + 40];
    bool opened = false;
    if(directory == FSE_OK || directory == FSE_EXIST) {
        for(unsigned i = 0; i < 100; ++i) {
            snprintf(path, sizeof(path), SIGNAL_DIRECTORY "/signal_%lu_%02u.csv", timestamp, i);
            opened = storage_file_open(file, path, FSAM_WRITE, FSOM_CREATE_NEW);
            if(opened) break;
            const FS_Error error = storage_file_get_error(file);
            storage_file_close(file);
            if(error != FSE_EXIST) break;
        }
    }
    bool success = opened;
    if(opened) {
        static const char header[] = "radio,address,address_type,elapsed_ms,rssi_dbm\n";
        success = storage_file_write(file, header, sizeof(header) - 1) == sizeof(header) - 1;
        for(uint8_t i = 0; success && i < tracker->history.count; ++i) {
            const SignalSample sample = signal_history_at(&tracker->history, i);
            char value[8] = "";
            if(sample.rssi != SignalMissing) snprintf(value, sizeof(value), "%d", sample.rssi);
            const uint8_t* a = tracker->address;
            char row[72];
            const int n = snprintf(
                row,
                sizeof(row),
                "%s,%02X:%02X:%02X:%02X:%02X:%02X,%u,%lu,%s\n",
                tracker->ble ? "ble" : "wifi",
                a[0],
                a[1],
                a[2],
                a[3],
                a[4],
                a[5],
                (unsigned)tracker->address_type,
                (unsigned long)sample.elapsed_ms,
                value);
            success = n > 0 && (size_t)n < sizeof(row) &&
                      storage_file_write(file, row, (size_t)n) == (size_t)n;
        }
        if(success) success = storage_file_sync(file);
        if(!storage_file_close(file)) success = false;
        if(!success) storage_common_remove(storage, path);
    }
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
    return success;
}
