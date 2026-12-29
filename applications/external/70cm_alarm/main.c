// SPDX-License-Identifier: GPL-3.0-only
#include "alarm.h"

#include <furi.h>
#include <furi_hal_rtc.h>
#include <gui/gui.h>
#include <lib/subghz/devices/devices.h>
#include <lib/subghz/devices/cc1101_int/cc1101_int_interconnect.h>
#include <notification/notification_messages.h>
#include <storage/storage.h>
#include <stdio.h>
#include <string.h>

#define SETTINGS_DIR    EXT_PATH("apps_data/70cm_alarm")
#define SETTINGS_FILE   SETTINGS_DIR "/settings.bin"
#define SETTINGS_TEMP   SETTINGS_DIR "/settings.tmp"
#define SETTINGS_BACKUP SETTINGS_DIR "/settings.bak"

enum {
    SampleMs = 20,
    VisitSamples = 5,
    MenuItems = 5,
    ListRows = 4
};
typedef enum {
    Home,
    Channels,
    Edit,
    Remove,
    Calibrate,
    Monitor,
    RecalibrateHit
} Screen;

/* Based on the FM238 preset in Flipper Devices' GPLv3 firmware,
 * lib/subghz/devices/cc1101_configs.c. The RX bandwidth is narrowed for RSSI monitoring.
 */
static uint8_t rx_preset[] = {
    0x02, 0x0D, /* IOCFG0 */
    0x0B, 0x06, /* FSCTRL1 */
    0x08, 0x32, /* PKTCTRL0 */
    0x07, 0x04, /* PKTCTRL1 */
    0x14, 0x00, /* MDMCFG0 */
    0x13, 0x02, /* MDMCFG1 */
    0x12, 0x00, /* MDMCFG2: 2-FSK, no sync or carrier-sense qualifier */
    0x11, 0x83, /* MDMCFG3 */
    0x10, 0xF7, /* MDMCFG4: 58.04 kHz filter */
    0x15, 0x04, /* DEVIATN */
    0x18, 0x18, /* MCSM0: calibrate on transition from idle to RX */
    0x19, 0x16, /* FOCCFG */
    0x1D, 0x91, /* AGCCTRL0 */
    0x1C, 0x00, /* AGCCTRL1 */
    0x1B, 0x07, /* AGCCTRL2 */
    0x20, 0xFB, /* WORCTRL */
    0x22, 0x10, /* FREND0 */
    0x21, 0x56, /* FREND1 */
    0,    0, /* End of register list */
    0,    0,    0, 0, 0, 0, 0, 0, /* No transmit power entries */
};

static const NotificationSequence alarm_pattern = {
    &message_green_255,
    &message_vibro_on,
    &message_delay_100,
    &message_vibro_off,
    &message_green_0,
    &message_delay_100,
    &message_green_255,
    &message_delay_100,
    &message_green_0,
    NULL,
};

static const NotificationSequence alarm_off = {&message_vibro_off, &message_green_0, NULL};

typedef struct {
    AlarmSettings settings;
    AlarmDetector detector;
    Storage* storage;
    NotificationApp* notification;
    const SubGhzDevice* radio;
    FuriMutex* lock;
    FuriMessageQueue* input;
    Screen screen;
    bool running;
    bool save_failed;
    bool backlight_on;
    const char* status;
    char pmr_status[32];
    uint8_t menu;
    uint8_t row;
    uint8_t digit;
    uint8_t channel;
    uint8_t sample_channel;
    uint8_t resume_channel;
    uint8_t samples;
    char digits[10];
    int16_t calibration[CalibrationSamples];
    int16_t calibrated[ChannelLimit];
    int16_t rssi;
    int16_t last_rssi;
    DateTime last_hit_time;
    uint8_t last_channel;
    bool has_sample;
    bool has_hit;
    bool alarm_played;
    bool alarm_pending;
    uint32_t alarm_tick;
    uint32_t next_sample;
} App;

static bool settings_read(Storage* storage, const char* path, AlarmSettings* settings) {
    File* file = storage_file_alloc(storage);
    bool valid = false;
    if(storage_file_open(file, path, FSAM_READ, FSOM_OPEN_EXISTING)) {
        uint8_t data[sizeof(*settings)];
        uint64_t size = storage_file_size(file);
        valid = size <= sizeof(data) && storage_file_read(file, data, size) == size &&
                alarm_settings_decode(settings, data, size);
    }
    storage_file_free(file);
    return valid;
}

static void settings_load(App* app) {
    if(settings_read(app->storage, SETTINGS_FILE, &app->settings)) return;
    if(settings_read(app->storage, SETTINGS_BACKUP, &app->settings)) return;
    app->settings = alarm_defaults();
    if(storage_common_stat(app->storage, SETTINGS_FILE, NULL) == FSE_OK ||
       storage_common_stat(app->storage, SETTINGS_BACKUP, NULL) == FSE_OK) {
        app->status = "Settings reset";
    }
}

static bool settings_write(App* app) {
    Storage* storage = app->storage;
    if(!storage_simply_mkdir(storage, EXT_PATH("apps_data")) ||
       !storage_simply_mkdir(storage, SETTINGS_DIR))
        return false;
    File* file = storage_file_alloc(storage);
    bool written = storage_file_open(file, SETTINGS_TEMP, FSAM_WRITE, FSOM_CREATE_ALWAYS) &&
                   storage_file_write(file, &app->settings, sizeof(app->settings)) ==
                       sizeof(app->settings) &&
                   storage_file_sync(file);
    storage_file_free(file);
    if(!written) return false;

    AlarmSettings previous;
    if(settings_read(storage, SETTINGS_FILE, &previous)) {
        if(!storage_simply_remove(storage, SETTINGS_BACKUP) ||
           storage_common_rename(storage, SETTINGS_FILE, SETTINGS_BACKUP) != FSE_OK) {
            return false;
        }
    } else if(!storage_simply_remove(storage, SETTINGS_FILE)) {
        return false;
    }
    if(storage_common_rename(storage, SETTINGS_TEMP, SETTINGS_FILE) != FSE_OK) return false;
    storage_simply_remove(storage, SETTINGS_BACKUP);
    return true;
}

static void settings_save(App* app) {
    app->save_failed = !settings_write(app);
}

static void tune(App* app, uint8_t channel) {
    subghz_devices_idle(app->radio);
    subghz_devices_set_frequency(app->radio, app->settings.frequency[channel]);
    subghz_devices_set_rx(app->radio);
    app->channel = channel;
    app->samples = 0;
    app->detector.consecutive = 0;
    app->next_sample = furi_get_tick() + furi_ms_to_ticks(SampleMs);
}

static void radio_stop(App* app) {
    if(!app->radio) return;
    subghz_devices_idle(app->radio);
    subghz_devices_sleep(app->radio);
    subghz_devices_deinit();
    app->radio = NULL;
    if(app->backlight_on) {
        notification_message_block(app->notification, &sequence_display_backlight_enforce_auto);
        app->backlight_on = false;
    }
    if(app->alarm_played) notification_message_block(app->notification, &alarm_off);
    app->alarm_played = false;
    app->alarm_pending = false;
}

static void radio_start(App* app, Screen screen) {
    uint8_t first = app->settings.selected;
    if(screen == Calibrate || app->settings.hopping) first = 0;
    if(screen == Monitor) {
        uint8_t end = app->settings.hopping ? app->settings.count : first + 1;
        for(uint8_t i = first; i < end; i++) {
            if(app->settings.noise[i] == NoiseUnknown) {
                app->status = "Calibrate first";
                return;
            }
        }
    }
    subghz_devices_init();
    app->radio = subghz_devices_get_by_name(SUBGHZ_DEVICE_CC1101_INT_NAME);
    if(!app->radio) {
        subghz_devices_deinit();
        app->status = "Radio unavailable";
        return;
    }
    subghz_devices_begin(app->radio); /* The built-in device has no begin hook. */
    subghz_devices_reset(app->radio);
    subghz_devices_load_preset(app->radio, FuriHalSubGhzPresetCustom, rx_preset);
    app->detector = (AlarmDetector){0};
    app->has_sample = false;
    app->has_hit = false;
    app->screen = screen;
    tune(app, first);
}

static void resume_scan(App* app) {
    app->has_sample = false;
    app->screen = Monitor;
    tune(app, app->resume_channel);
}

static void calibration_sample(App* app, int16_t rssi) {
    app->calibration[app->samples++] = rssi;
    if(app->samples != CalibrationSamples) return;

    int16_t noise = alarm_noise_percentile(app->calibration);
    if(app->screen == RecalibrateHit) {
        app->settings.noise[app->channel] = noise;
        settings_save(app);
        app->status = "Hit noise updated";
        resume_scan(app);
        return;
    }

    app->calibrated[app->channel] = noise;
    if(app->channel + 1 < app->settings.count) {
        tune(app, app->channel + 1);
        return;
    }
    memcpy(
        app->settings.noise,
        app->calibrated,
        app->settings.count * sizeof(app->settings.noise[0]));
    radio_stop(app);
    app->screen = Home;
    app->status = "Noise floor saved";
    settings_save(app);
}

static void radio_update(App* app, uint32_t now) {
    if(!app->radio || (int32_t)(now - app->next_sample) < 0) return;
    if(app->screen == Monitor && app->settings.hopping && app->settings.count > 1 &&
       app->samples == VisitSamples) {
        tune(app, (app->channel + 1) % app->settings.count);
        return;
    }
    if((now - app->next_sample) >= furi_ms_to_ticks(SampleMs)) {
        app->detector.consecutive = 0;
    }
    app->next_sample = now + furi_ms_to_ticks(SampleMs);
    int16_t rssi = (int16_t)(2.0f * subghz_devices_get_rssi(app->radio));
    if(app->screen == Calibrate || app->screen == RecalibrateHit) {
        calibration_sample(app, rssi);
        return;
    }
    app->rssi = rssi;
    app->sample_channel = app->channel;
    app->has_sample = true;

    if(app->samples < VisitSamples) app->samples++;
    int16_t delta = rssi - app->settings.noise[app->channel];
    if(alarm_sample(&app->detector, app->channel, delta, app->settings.threshold)) {
        app->last_channel = app->channel;
        app->last_rssi = rssi;
        furi_hal_rtc_get_datetime(&app->last_hit_time);
        app->has_hit = true;
        app->alarm_pending = true;
        app->status = NULL;
    }
    if(app->alarm_pending &&
       (!app->alarm_played || now - app->alarm_tick >= furi_ms_to_ticks(350))) {
        notification_message(app->notification, &alarm_pattern);
        app->alarm_pending = false;
        app->alarm_played = true;
        app->alarm_tick = now;
    }
}

static void format_frequency(char* line, size_t size, uint32_t hz) {
    snprintf(
        line, size, "%lu.%06lu", (unsigned long)(hz / 1000000), (unsigned long)(hz % 1000000));
}

static void format_half(char* line, size_t size, int16_t half) {
    unsigned magnitude = half < 0 ? -half : half;
    snprintf(line, size, "%s%u.%u", half < 0 ? "-" : "", magnitude / 2, (magnitude % 2) * 5);
}

static void draw_row(Canvas* canvas, uint8_t y, bool cursor, const char* text) {
    if(cursor) {
        canvas_draw_box(canvas, 0, y - 8, 128, 10);
        canvas_set_color(canvas, ColorWhite);
    }
    canvas_draw_str(canvas, 3, y, text);
    canvas_set_color(canvas, ColorBlack);
}

static void draw_home(const App* app, Canvas* canvas) {
    char line[36];
    const char* heading = app->status ? app->status : "70cm Funkalarm";
    if(app->save_failed) heading = "SD error: settings in RAM";
    canvas_draw_str(canvas, 3, 8, heading);
    draw_row(canvas, 18, app->menu == 0, "Start");
    draw_row(canvas, 28, app->menu == 1, app->settings.hopping ? "Mode: Hopping" : "Mode: Single");
    snprintf(line, sizeof(line), "Threshold: %u dB", app->settings.threshold);
    draw_row(canvas, 38, app->menu == 2, line);
    snprintf(line, sizeof(line), "Frequencies (%u)", app->settings.count);
    draw_row(canvas, 48, app->menu == 3, line);
    draw_row(canvas, 58, app->menu == 4, "Measure quiet channels");
}

static void draw_channels(const App* app, Canvas* canvas) {
    uint8_t first = app->row < ListRows ? 0 : app->row - ListRows + 1;
    uint8_t pmr_row = app->settings.count + (app->settings.count < ChannelLimit);
    canvas_draw_str(canvas, 3, 8, "Frequencies (MHz)");
    for(uint8_t i = first; i <= pmr_row && i < first + ListRows; i++) {
        char line[32];
        if(i == pmr_row) {
            snprintf(line, sizeof(line), "+ Add PMR446 channels");
        } else if(i == app->settings.count) {
            snprintf(line, sizeof(line), "+ Add frequency");
        } else {
            char freq[12];
            format_frequency(freq, sizeof(freq), app->settings.frequency[i]);
            snprintf(
                line,
                sizeof(line),
                "%c %s%s",
                i == app->settings.selected ? '*' : ' ',
                freq,
                app->settings.noise[i] == NoiseUnknown ? "  ?" : "");
        }
        draw_row(canvas, 19 + (i - first) * 11, i == app->row, line);
    }
    const char* hint = app->row == pmr_row ? "OK import missing channels" :
                                             "OK select  > edit  < delete";
    canvas_draw_str(canvas, 2, 63, app->status ? app->status : hint);
}

static void draw_editor(const App* app, Canvas* canvas) {
    if(app->screen == Remove) {
        char freq[12];
        format_frequency(freq, sizeof(freq), app->settings.frequency[app->row]);
        canvas_draw_str(canvas, 3, 13, "Delete frequency?");
        canvas_draw_str(canvas, 3, 31, freq);
        canvas_draw_str(canvas, 3, 59, "OK delete    Back cancel");
        return;
    }
    canvas_draw_str(canvas, 3, 11, "Frequency in MHz");
    for(uint8_t i = 0; i < 9; i++) {
        uint8_t x = 25 + i * 8 + (i >= 3 ? 5 : 0);
        char character[] = {app->digits[i], '\0'};
        canvas_draw_str(canvas, x, 33, character);
        if(i == app->digit) canvas_draw_line(canvas, x, 35, x + 5, 35);
    }
    canvas_draw_str(canvas, 49, 33, ".");
    canvas_draw_str(canvas, 3, 60, app->status ? app->status : "Arrows edit    OK save");
}

static void draw_scan_status(const App* app, Canvas* canvas) {
    const char* text = "Back stop   > light";
    if(app->has_hit) text = "OK clear   Hold noise";
    if(app->status) text = app->status;
    if(app->save_failed) text = "SD error";
    canvas_draw_str(canvas, 3, 63, text);
    if(app->backlight_on) {
        canvas_draw_box(canvas, 119, 57, 5, 5);
    } else {
        canvas_draw_str(canvas, 107, 63, "A");
        canvas_draw_frame(canvas, 119, 57, 5, 5);
    }
    canvas_draw_dot(canvas, 121, 55);
    canvas_draw_dot(canvas, 121, 63);
    canvas_draw_dot(canvas, 117, 59);
    canvas_draw_dot(canvas, 125, 59);
    canvas_draw_dot(canvas, 118, 56);
    canvas_draw_dot(canvas, 124, 56);
    canvas_draw_dot(canvas, 118, 62);
    canvas_draw_dot(canvas, 124, 62);
}

static void draw_radio(const App* app, Canvas* canvas) {
    char line[40];
    char freq[12];
    uint8_t channel = app->has_sample && app->screen == Monitor ? app->sample_channel :
                                                                  app->channel;
    format_frequency(freq, sizeof(freq), app->settings.frequency[channel]);
    if(app->screen == Calibrate || app->screen == RecalibrateHit) {
        if(app->screen == RecalibrateHit) {
            snprintf(line, sizeof(line), "Measuring hit noise");
        } else {
            snprintf(
                line, sizeof(line), "Measuring noise %u/%u", app->channel + 1, app->settings.count);
        }
        canvas_draw_str(canvas, 3, 11, line);
        snprintf(line, sizeof(line), "%s MHz", freq);
        canvas_draw_str(canvas, 3, 27, line);
        canvas_draw_frame(canvas, 3, 35, 122, 8);
        canvas_draw_box(canvas, 4, 36, 120 * app->samples / CalibrationSamples, 6);
        canvas_draw_str(canvas, 3, 61, "Back cancel");
        return;
    }
    const char* mode = app->settings.hopping ? "Hop" : "Single";
    snprintf(line, sizeof(line), "%s %s MHz", mode, freq);
    canvas_draw_str(canvas, 3, 9, line);
    if(app->has_sample) {
        char value[10];
        char delta[10];
        format_half(value, sizeof(value), app->rssi);
        format_half(delta, sizeof(delta), app->rssi - app->settings.noise[channel]);
        snprintf(line, sizeof(line), "RSSI %s dBm  D %s dB", value, delta);
        if(canvas_string_width(canvas, line) > 122) {
            snprintf(line, sizeof(line), "%s dBm  D %s dB", value, delta);
        }
        canvas_draw_str(canvas, 3, 20, line);
        format_half(value, sizeof(value), app->settings.noise[channel]);
        snprintf(line, sizeof(line), "Noise %s / Thr %u dB", value, app->settings.threshold);
        canvas_draw_str(canvas, 3, 31, line);
    }
    if(app->has_hit) {
        char value[10];
        format_frequency(freq, sizeof(freq), app->settings.frequency[app->last_channel]);
        format_half(value, sizeof(value), app->last_rssi);
        snprintf(line, sizeof(line), "Hit %s  %s dBm", freq, value);
        draw_row(canvas, 42, true, line);
        const DateTime* hit = &app->last_hit_time;
        snprintf(
            line,
            sizeof(line),
            "%02u.%02u.%04u %02u:%02u:%02u",
            hit->day,
            hit->month,
            hit->year,
            hit->hour,
            hit->minute,
            hit->second);
        canvas_draw_str(canvas, 3, 53, line);
    }
    draw_scan_status(app, canvas);
}

static void draw(Canvas* canvas, void* context) {
    App* app = context;
    furi_mutex_acquire(app->lock, FuriWaitForever);
    canvas_clear(canvas);
    canvas_set_font(canvas, FontSecondary);
    switch(app->screen) {
    case Home:
        draw_home(app, canvas);
        break;
    case Channels:
        draw_channels(app, canvas);
        break;
    case Edit:
    case Remove:
        draw_editor(app, canvas);
        break;
    case Calibrate:
    case RecalibrateHit:
    case Monitor:
        draw_radio(app, canvas);
        break;
    }
    furi_mutex_release(app->lock);
}

static void queue_input(InputEvent* event, void* context) {
    if(event->type == InputTypeShort || event->type == InputTypeRepeat ||
       (event->type == InputTypeLong && event->key == InputKeyOk)) {
        furi_message_queue_put(context, event, 0);
    }
}

static void home_key(App* app, InputKey key) {
    if(key == InputKeyBack) {
        app->running = false;
    } else if(key == InputKeyUp) {
        app->menu = (app->menu + MenuItems - 1) % MenuItems;
    } else if(key == InputKeyDown) {
        app->menu = (app->menu + 1) % MenuItems;
    } else if(app->menu == 1 && (key == InputKeyLeft || key == InputKeyRight || key == InputKeyOk)) {
        app->settings.hopping = !app->settings.hopping;
        settings_save(app);
    } else if(app->menu == 2 && (key == InputKeyLeft || key == InputKeyRight)) {
        int threshold = app->settings.threshold + (key == InputKeyRight ? 1 : -1);
        if(threshold >= ThresholdMin && threshold <= ThresholdMax) {
            app->settings.threshold = threshold;
            settings_save(app);
        }
    } else if(key == InputKeyOk) {
        if(app->menu == 0) radio_start(app, Monitor);
        if(app->menu == 3) {
            app->row = app->settings.selected;
            app->screen = Channels;
        }
        if(app->menu == 4) radio_start(app, Calibrate);
    }
}

static void channel_key(App* app, InputKey key) {
    uint8_t pmr_row = app->settings.count + (app->settings.count < ChannelLimit);
    uint8_t rows = pmr_row + 1;
    if(key == InputKeyBack) {
        app->screen = Home;
    } else if(key == InputKeyUp) {
        app->row = (app->row + rows - 1) % rows;
    } else if(key == InputKeyDown) {
        app->row = (app->row + 1) % rows;
    } else if(key == InputKeyLeft && app->row < app->settings.count) {
        if(app->settings.count > 1)
            app->screen = Remove;
        else
            app->status = "Keep one frequency";
    } else if(app->row == pmr_row) {
        if(key != InputKeyOk) return;
        uint8_t omitted;
        uint8_t added = alarm_add_pmr(&app->settings, &omitted);
        if(added) settings_save(app);
        if(app->save_failed) {
            app->status = "SD error: settings in RAM";
        } else if(omitted) {
            snprintf(
                app->pmr_status, sizeof(app->pmr_status), "Added %u, %u no space", added, omitted);
            app->status = app->pmr_status;
        } else if(added) {
            snprintf(app->pmr_status, sizeof(app->pmr_status), "Added %u PMR channels", added);
            app->status = app->pmr_status;
        } else {
            app->status = "PMR channels already added";
        }
    } else if(key == InputKeyRight || (key == InputKeyOk && app->row == app->settings.count)) {
        uint32_t hz = app->settings.frequency[app->settings.selected];
        if(app->row < app->settings.count) hz = app->settings.frequency[app->row];
        snprintf(app->digits, sizeof(app->digits), "%09lu", (unsigned long)hz);
        app->digit = 3;
        app->screen = Edit;
    } else if(key == InputKeyOk) {
        app->settings.selected = app->row;
        settings_save(app);
        app->screen = Home;
    }
}

static void edit_key(App* app, InputKey key) {
    if(key == InputKeyBack) {
        app->screen = Channels;
    } else if(key == InputKeyLeft) {
        app->digit = (app->digit + 8) % 9;
    } else if(key == InputKeyRight) {
        app->digit = (app->digit + 1) % 9;
    } else if(key == InputKeyUp || key == InputKeyDown) {
        unsigned step = key == InputKeyUp ? 1 : 9;
        app->digits[app->digit] = '0' + (app->digits[app->digit] - '0' + step) % 10;
    } else if(key == InputKeyOk) {
        uint32_t hz = 0;
        for(uint8_t i = 0; i < 9; i++)
            hz = hz * 10 + app->digits[i] - '0';
        if(!alarm_settings_set(&app->settings, app->row, hz)) {
            app->status = alarm_frequency_valid(hz) ? "Already in list" : "430-440 or PMR446";
            return;
        }
        settings_save(app);
        app->screen = Channels;
    }
}

static void handle_key(App* app, InputEvent event) {
    InputKey key = event.key;
    if(event.type == InputTypeLong) {
        if(app->screen == Monitor && app->has_hit) {
            app->resume_channel = app->channel;
            app->screen = RecalibrateHit;
            app->status = NULL;
            tune(app, app->last_channel);
        }
        return;
    }
    if(event.type == InputTypeRepeat &&
       (app->screen != Edit || key == InputKeyOk || key == InputKeyBack))
        return;
    app->status = NULL;
    switch(app->screen) {
    case Home:
        home_key(app, key);
        break;
    case Channels:
        channel_key(app, key);
        break;
    case Edit:
        edit_key(app, key);
        break;
    case Remove:
        if(key == InputKeyOk) {
            alarm_settings_remove(&app->settings, app->row);
            app->row = app->settings.selected;
            settings_save(app);
        }
        if(key == InputKeyOk || key == InputKeyBack) app->screen = Channels;
        break;
    case RecalibrateHit:
        if(key == InputKeyBack) resume_scan(app);
        break;
    case Calibrate:
    case Monitor:
        if(key == InputKeyBack) {
            radio_stop(app);
            app->screen = Home;
        } else if(app->screen == Monitor && key == InputKeyOk) {
            app->has_hit = false;
        } else if(app->screen == Monitor && key == InputKeyRight) {
            app->backlight_on = !app->backlight_on;
            notification_message(
                app->notification,
                app->backlight_on ? &sequence_display_backlight_enforce_on :
                                    &sequence_display_backlight_enforce_auto);
        }
        break;
    }
}

int32_t radio_alarm_app(void* context) {
    UNUSED(context);
    App* app = calloc(1, sizeof(App));
    app->running = true;
    app->storage = furi_record_open(RECORD_STORAGE);
    app->notification = furi_record_open(RECORD_NOTIFICATION);
    app->lock = furi_mutex_alloc(FuriMutexTypeNormal);
    app->input = furi_message_queue_alloc(16, sizeof(InputEvent));
    settings_load(app);

    Gui* gui = furi_record_open(RECORD_GUI);
    ViewPort* viewport = view_port_alloc();
    view_port_draw_callback_set(viewport, draw, app);
    view_port_input_callback_set(viewport, queue_input, app->input);
    gui_add_view_port(gui, viewport, GuiLayerFullscreen);
    uint32_t last_draw = furi_get_tick();
    while(app->running) {
        uint32_t now = furi_get_tick();
        int32_t remaining = (int32_t)(app->next_sample - now);
        uint32_t timeout = app->radio ? (remaining > 0 ? (uint32_t)remaining : 0) :
                                        FuriWaitForever;
        InputEvent event;
        bool input = furi_message_queue_get(app->input, &event, timeout) == FuriStatusOk;
        furi_mutex_acquire(app->lock, FuriWaitForever);
        if(input) handle_key(app, event);
        now = furi_get_tick();
        bool receiving = app->radio != NULL;
        radio_update(app, now);
        furi_mutex_release(app->lock);
        if(input || receiving != (app->radio != NULL) ||
           now - last_draw >= furi_ms_to_ticks(100)) {
            view_port_update(viewport);
            last_draw = now;
        }
    }

    radio_stop(app);
    if(app->save_failed) settings_save(app);
    gui_remove_view_port(gui, viewport);
    view_port_free(viewport);
    furi_message_queue_free(app->input);
    furi_mutex_free(app->lock);
    furi_record_close(RECORD_GUI);
    furi_record_close(RECORD_NOTIFICATION);
    furi_record_close(RECORD_STORAGE);
    free(app);
    return 0;
}
