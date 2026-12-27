#include "survey.h"

#include <furi.h>
#include <furi_hal_subghz.h>
#include <furi_hal_power.h>
#include <furi_hal_rtc.h>
#include <gui/gui.h>
#include <gui/view_port.h>
#include <storage/storage.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define DATA_DIR          EXT_PATH("apps_data/bandsurvey")
#define USB_PRESENT_VOLTS 4.0f
#define USB_POLL_MS       100u

extern const uint8_t subghz_device_cc1101_preset_ook_650khz_async_regs[];

typedef enum {
    Ready,
    Recording,
    Finished,
} Phase;

typedef struct {
    FuriMutex* mutex;
    Phase phase;
    SurveyButton button;
    SurveyStop request;
    bool exit;
    bool back_down;
    bool usb;
    uint32_t usb_poll;
    bool usb_known;
    bool usb_sample;
    uint32_t begin;
    uint64_t sd_minutes;
    bool sd_known;
    uint32_t duration;
    SurveyProgress progress;
    SurveyResult result;
    Storage* storage;
    File* file;
    char path[96];
} App;

static void lock(App* app) {
    furi_check(furi_mutex_acquire(app->mutex, FuriWaitForever) == FuriStatusOk);
}

static void unlock(App* app) {
    furi_check(furi_mutex_release(app->mutex) == FuriStatusOk);
}

static uint32_t tick(void* context) {
    UNUSED(context);
    return furi_get_tick();
}

static bool free_space(void* context, uint64_t* available) {
    App* app = context;
    uint64_t total;
    return storage_common_fs_info(app->storage, EXT_PATH(""), &total, available) == FSE_OK;
}

static bool create(void* context) {
    App* app = context;
    FS_Error status = storage_common_mkdir(app->storage, DATA_DIR);
    if(status != FSE_OK && status != FSE_EXIST) return false;
    uint32_t stamp = furi_hal_rtc_get_timestamp();
    for(unsigned suffix = 0; suffix < 10000; suffix++) {
        int length = snprintf(
            app->path, sizeof(app->path), DATA_DIR "/%lu-%04u.sgs", (unsigned long)stamp, suffix);
        if(length < 0 || (size_t)length >= sizeof(app->path)) return false;
        FS_Error exists = storage_common_stat(app->storage, app->path, NULL);
        if(exists == FSE_OK) continue;
        if(exists != FSE_NOT_EXIST) return false;
        if(storage_file_open(app->file, app->path, FSAM_WRITE, FSOM_CREATE_NEW)) return true;
        FS_Error error = storage_file_get_error(app->file);
        if(!storage_file_close(app->file) || error != FSE_EXIST) return false;
    }
    return false;
}

static size_t write_data(void* context, const uint8_t* data, size_t size) {
    return storage_file_write(((App*)context)->file, data, size);
}

static bool sync_data(void* context) {
    return storage_file_sync(((App*)context)->file);
}

static bool close_data(void* context) {
    return storage_file_close(((App*)context)->file);
}

static bool verify(void* context, uint64_t size, const uint8_t* tail, size_t tail_size) {
    App* app = context;
    uint8_t actual[SURVEY_END_SIZE];
    if(size > SURVEY_MAX_BYTES || tail_size != sizeof(actual) || size < tail_size) return false;
    bool opened = storage_file_open(app->file, app->path, FSAM_READ, FSOM_OPEN_EXISTING);
    bool good = opened && storage_file_size(app->file) == size &&
                storage_file_seek(app->file, (uint32_t)(size - tail_size), true) &&
                storage_file_read(app->file, actual, sizeof(actual)) == sizeof(actual) &&
                !memcmp(actual, tail, sizeof(actual));
    bool closed = storage_file_close(app->file);
    return good && closed;
}

static bool radio_begin(void* context) {
    UNUSED(context);
    furi_hal_subghz_reset();
    furi_hal_subghz_idle();
    furi_hal_subghz_load_custom_preset(subghz_device_cc1101_preset_ook_650khz_async_regs);
    return true;
}

static void radio_end(void* context) {
    UNUSED(context);
    furi_hal_subghz_idle();
    furi_hal_subghz_sleep();
}

static SurveyVisit visit(void* context, uint32_t frequency, int8_t* reading) {
    UNUSED(context);
    if(!furi_hal_subghz_is_frequency_valid(frequency)) {
        furi_delay_ms(3);
        return SurveyVisitTune;
    }
    furi_hal_subghz_idle();
    uint32_t actual = furi_hal_subghz_set_frequency(frequency);
    uint32_t error = actual > frequency ? actual - frequency : frequency - actual;
    if(error > 400u) {
        furi_delay_ms(3);
        return SurveyVisitTune;
    }
    FuriHalSubGhzPath path;
    if(frequency <= 348000000u)
        path = FuriHalSubGhzPath315;
    else if(frequency <= 464000000u)
        path = FuriHalSubGhzPath433;
    else
        path = FuriHalSubGhzPath868;
    furi_hal_subghz_set_path(path);
    furi_hal_subghz_rx();
    furi_delay_ms(3);
    float dbm = furi_hal_subghz_get_rssi();
    if(!(dbm >= -200.0f && dbm <= 127.0f)) return SurveyVisitReading;
    *reading = dbm < -127.0f ? -127 : (int8_t)dbm;
    return SurveyVisitOk;
}

static bool usb(void* context) {
    App* app = context;
    uint32_t now = tick(app);
    if(!app->usb_known || now - app->usb_poll >= USB_POLL_MS) {
        app->usb_sample = furi_hal_power_get_usb_voltage() >= USB_PRESENT_VOLTS;
        app->usb_known = true;
        app->usb_poll = now;
    }
    return app->usb_sample;
}

static uint8_t battery(void* context) {
    UNUSED(context);
    return furi_hal_power_get_pct();
}

static SurveyStop stop_requested(void* context) {
    App* app = context;
    lock(app);
    SurveyStop request = app->request;
    unlock(app);
    return request;
}

static void progress(void* context, const SurveyProgress* progress) {
    App* app = context;
    bool usb_present = usb(app);
    lock(app);
    app->progress = *progress;
    app->usb = usb_present;
    unlock(app);
}

static int32_t record(void* context) {
    App* app = context;
    app->storage = furi_record_open(RECORD_STORAGE);
    app->file = storage_file_alloc(app->storage);
    SurveyOps ops = {
        .context = app,
        .create = create,
        .write = write_data,
        .sync = sync_data,
        .close = close_data,
        .verify = verify,
        .free_space = free_space,
        .radio_begin = radio_begin,
        .radio_end = radio_end,
        .visit = visit,
        .tick = tick,
        .usb = usb,
        .battery = battery,
        .stop_requested = stop_requested,
        .progress = progress,
    };
    SurveyResult result = {0};
    if(app->file && furi_kernel_get_tick_frequency() == 1000) {
        result = survey_run(&ops, furi_hal_rtc_get_timestamp());
    }
    if(app->file) storage_file_free(app->file);
    furi_record_close(RECORD_STORAGE);
    lock(app);
    app->result = result;
    app->progress = result.progress;
    app->duration = tick(app) - app->begin;
    app->back_down = false;
    app->phase = Finished;
    unlock(app);
    return 0;
}

static const char* quality_text(SurveyQuality quality) {
    switch(quality) {
    case SurveyUsable:
        return "Usable";
    case SurveyLimited:
        return "Limited";
    default:
        return "Invalid";
    }
}

static const char* stop_text(SurveyStop stop) {
    switch(stop) {
    case SurveyStopUser:
        return "User stop";
    case SurveyStopBattery:
        return "Low battery";
    case SurveyStopSpace:
        return "Space limit";
    case SurveyStopRadio:
        return "Radio fault";
    case SurveyStopStall:
        return "Worker stalled";
    default:
        return "Recording error";
    }
}

static const char* failure_text(SurveyFailure failure) {
    switch(failure) {
    case SurveyFailureStorage:
        return "Storage failed";
    case SurveyFailureWriteClose:
        return "Write/close failed";
    case SurveyFailureVerify:
        return "Save check failed";
    case SurveyFailureTest:
        return "Test interruption";
    default:
        return "Recording error";
    }
}

static void draw(Canvas* canvas, void* context) {
    App* app = context;
    lock(app);
    Phase phase = app->phase;
    SurveyProgress p = app->progress;
    SurveyResult r = app->result;
    SurveyStop request = app->request;
    uint32_t now = tick(app);
    uint32_t duration = phase == Finished ? app->duration : now - app->begin;
    uint32_t hold = survey_button_hold(&app->button, now);
    bool usb_present = app->usb;
    bool sd_known = app->sd_known;
    uint64_t sd_minutes = app->sd_minutes;
    unlock(app);
    canvas_clear(canvas);
    canvas_set_font(canvas, FontPrimary);
    char line[40];
    if(phase == Ready) {
#ifdef BANDSURVEY_TEST_ABORT_BEFORE_MARKER
        if(canvas_string_width(canvas, "Flipper Survey TEST") > 128)
            canvas_set_font(canvas, FontSecondary);
        canvas_draw_str(canvas, 0, 10, "Flipper Survey TEST");
#else
        canvas_draw_str(canvas, 0, 10, "Flipper Survey");
#endif
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str(canvas, 0, 24, "300-348 / 387-464 MHz");
        canvas_draw_str(canvas, 0, 36, "779-928 MHz");
        if(!sd_known)
            snprintf(line, sizeof(line), "Log limit unknown");
        else if(sd_minutes >= 60)
            snprintf(line, sizeof(line), "Log limit ~%luh", (unsigned long)(sd_minutes / 60));
        else
            snprintf(line, sizeof(line), "Log limit ~%lum", (unsigned long)sd_minutes);
        canvas_draw_str(canvas, 0, 48, line);
        canvas_draw_str(canvas, 0, 61, "OK to start");
        return;
    }
    if(phase == Finished) {
        canvas_draw_str(canvas, 0, 10, r.saved ? "Saved" : "Incomplete");
        canvas_set_font(canvas, FontSecondary);
        if(r.saved)
            snprintf(line, sizeof(line), "%s / %s", quality_text(r.quality), stop_text(r.stop));
        else
            snprintf(line, sizeof(line), "%s", failure_text(r.failure));
        canvas_draw_str(canvas, 0, 23, line);
        snprintf(
            line, sizeof(line), "%lu/%lu full", (unsigned long)p.full_rows, (unsigned long)p.rows);
        canvas_draw_str(canvas, 0, 35, line);
        snprintf(
            line,
            sizeof(line),
            "%llu valid samples",
            (unsigned long long)(p.valid[0] + p.valid[1] + p.valid[2]));
        canvas_draw_str(canvas, 0, 47, line);
        canvas_draw_str(
            canvas, 0, 61, p.identical || p.flat_band ? "Flat: inspect / Back" : "Back to exit");
        return;
    }
    const char* heading = "Recording";
    if(request == SurveyStopStall || p.worker_stalled)
        heading = "Worker stalled";
    else if(request == SurveyStopRadio || p.radio_fault)
        heading = "Radio fault";
    else if(request)
        heading = "Closing file";
    canvas_draw_str(canvas, 0, 10, heading);
    if(!request && !p.worker_stalled && !p.radio_fault) {
        uint32_t position = (now / 200u) % 4u;
        canvas_draw_box(canvas, 114 + (int32_t)(3u * position), 3, 3, 3);
    }
    canvas_set_font(canvas, FontSecondary);
    snprintf(
        line,
        sizeof(line),
        "%lum %lus   USB %s",
        (unsigned long)(duration / 60000u),
        (unsigned long)(duration / 1000u % 60u),
        usb_present ? "on" : "off");
    canvas_draw_str(canvas, 0, 24, line);
    snprintf(line, sizeof(line), "%lu sweeps", (unsigned long)p.rows);
    canvas_draw_str(canvas, 0, 36, line);
    snprintf(
        line,
        sizeof(line),
        "%llu valid samples",
        (unsigned long long)(p.valid[0] + p.valid[1] + p.valid[2]));
    canvas_draw_str(canvas, 0, 48, line);
    if(request == SurveyStopStall || p.worker_stalled)
        canvas_draw_str(canvas, 0, 61, "Waiting for worker");
    else if(!request) {
        canvas_draw_str(canvas, 0, 61, "Hold OK to stop");
        if(hold) canvas_draw_box(canvas, 88, 56, 40u * hold / SURVEY_HOLD_MS, 6);
    }
}

static void input(InputEvent* event, void* context) {
    App* app = context;
    if(event->type != InputTypePress && event->type != InputTypeRelease) return;
    lock(app);
    if(app->exit) {
        unlock(app);
        return;
    }
    if(event->key == InputKeyOk) {
        if(event->type == InputTypeRelease) {
            bool stop = survey_button_release(&app->button, tick(app));
            if(app->phase == Recording && !app->request && stop) app->request = SurveyStopUser;
        } else if(app->phase == Ready) {
            if(survey_button_press(&app->button, tick(app))) {
                app->back_down = false;
                app->phase = Recording;
                app->begin = tick(app);
                app->progress.last_progress = app->begin;
            }
        } else if(app->phase == Recording) {
            survey_button_press(&app->button, tick(app));
        }
    } else if(event->key == InputKeyBack) {
        app->exit = survey_back_event(
            &app->back_down, app->phase != Recording, event->type == InputTypePress);
    }
    unlock(app);
}

int32_t bandsurvey_app(void* context) {
    UNUSED(context);
    App* app = calloc(1, sizeof(App));
    if(!app) return 1;
    app->mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    app->storage = furi_record_open(RECORD_STORAGE);
    uint64_t space;
    app->sd_known = free_space(app, &space);
    if(app->sd_known && space > SURVEY_RESERVE + SURVEY_HEADER_SIZE + SURVEY_END_SIZE) {
        space -= SURVEY_RESERVE + SURVEY_HEADER_SIZE + SURVEY_END_SIZE;
        uint64_t file_limit = SURVEY_MAX_BYTES - SURVEY_HEADER_SIZE - SURVEY_END_SIZE;
        if(space > file_limit) space = file_limit;
        app->sd_minutes = (space / SURVEY_ROW_SIZE) * (SURVEY_VISITS * 3u) / 60000u;
    }
    furi_record_close(RECORD_STORAGE);
    ViewPort* viewport = view_port_alloc();
    view_port_draw_callback_set(viewport, draw, app);
    view_port_input_callback_set(viewport, input, app);
    Gui* gui = furi_record_open(RECORD_GUI);
    gui_add_view_port(gui, viewport, GuiLayerFullscreen);
    FuriThread* worker = furi_thread_alloc_ex("BandSurvey", 4096, record, app);
    bool launched = false;
    for(;;) {
        lock(app);
        bool exit = app->exit;
        Phase phase = app->phase;
        uint32_t now = tick(app);
        if(phase == Recording) {
            if(now - app->progress.last_progress >= SURVEY_STALL_MS)
                app->request = SurveyStopStall;
            else if(!app->request && survey_button_hold(&app->button, now) >= SURVEY_HOLD_MS)
                app->request = SurveyStopUser;
        }
        unlock(app);
        if(exit && phase != Recording) break;
        if(phase == Recording && !launched) {
            furi_thread_start(worker);
            launched = true;
        }
        view_port_update(viewport);
        furi_delay_ms(50);
    }
    if(launched) furi_thread_join(worker);
    furi_thread_free(worker);
    gui_remove_view_port(gui, viewport);
    view_port_free(viewport);
    furi_record_close(RECORD_GUI);
    furi_mutex_free(app->mutex);
    free(app);
    return 0;
}
