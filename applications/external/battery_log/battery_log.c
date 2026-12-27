#include <furi.h>
#include <gui/gui.h>
#include <input/input.h>
#include <storage/storage.h>
#include <furi_hal_power.h>
#include <furi_hal_rtc.h>
#include <string.h>

#define LOG_DIR   "/ext/apps_data/battlog"
#define LOG_FILE  LOG_DIR "/battery_log.csv"
#define SAMPLE_MS 5000u
#define HIST      110

typedef struct {
    bool logging;
    uint32_t samples;
    uint8_t pct;
    int mv;
    int temp_dc; // tenths of a degree C
    uint8_t health;
    bool charging;
    uint8_t hist[HIST];
    uint8_t hist_count;
    FuriMutex* mutex;
} LogState;

static void read_now(LogState* s) {
    uint8_t pct = furi_hal_power_get_pct();
    float v = furi_hal_power_get_battery_voltage(FuriHalPowerICFuelGauge);
    float t = furi_hal_power_get_battery_temperature(FuriHalPowerICFuelGauge);
    uint8_t health = furi_hal_power_get_bat_health_pct();
    bool charging = furi_hal_power_is_charging();
    furi_mutex_acquire(s->mutex, FuriWaitForever);
    s->pct = pct;
    s->mv = (int)(v * 1000.0f);
    s->temp_dc = (int)(t * 10.0f);
    s->health = health;
    s->charging = charging;
    furi_mutex_release(s->mutex);
}

static void push_hist(LogState* s, uint8_t pct) {
    if(s->hist_count < HIST) {
        s->hist[s->hist_count++] = pct;
    } else {
        memmove(s->hist, s->hist + 1, HIST - 1);
        s->hist[HIST - 1] = pct;
    }
}

static void log_row(Storage* storage, LogState* s) {
    File* f = storage_file_alloc(storage);
    if(storage_file_open(f, LOG_FILE, FSAM_WRITE, FSOM_OPEN_APPEND)) {
        char row[72];
        uint32_t ts = furi_hal_rtc_get_timestamp();
        int len = snprintf(
            row,
            sizeof(row),
            "%lu,%u,%d,%d.%d,%u,%u\n",
            (unsigned long)ts,
            s->pct,
            s->mv,
            s->temp_dc / 10,
            s->temp_dc % 10,
            s->health,
            s->charging ? 1u : 0u);
        storage_file_write(f, row, len);
    }
    storage_file_close(f);
    storage_file_free(f);
}

static void draw_cb(Canvas* c, void* ctx) {
    LogState* s = ctx;
    furi_mutex_acquire(s->mutex, FuriWaitForever);

    canvas_clear(c);
    canvas_set_font(c, FontPrimary);
    canvas_draw_str(c, 2, 11, "Battery Log");
    canvas_set_font(c, FontSecondary);

    char line[40];
    snprintf(
        line, sizeof(line), "%u%%  %dmV  %d.%dC", s->pct, s->mv, s->temp_dc / 10, s->temp_dc % 10);
    canvas_draw_str(c, 2, 22, line);

    snprintf(
        line,
        sizeof(line),
        "%s  n=%lu",
        s->logging ? (s->charging ? "LOG+chg" : "LOGGING") : "idle",
        (unsigned long)s->samples);
    canvas_draw_str(c, 2, 32, line);

    // trend graph of recent charge %
    const int gx = 2, gy = 36, gw = HIST, gh = 26;
    canvas_draw_frame(c, gx, gy, gw + 2, gh);
    for(uint8_t i = 0; i < s->hist_count; i++) {
        int h = (s->hist[i] * (gh - 2)) / 100;
        canvas_draw_line(c, gx + 1 + i, gy + gh - 1, gx + 1 + i, gy + gh - 1 - h);
    }

    furi_mutex_release(s->mutex);
}

static void input_cb(InputEvent* e, void* ctx) {
    FuriMessageQueue* q = ctx;
    furi_message_queue_put(q, e, FuriWaitForever);
}

int32_t battlog_app(void* p) {
    UNUSED(p);
    LogState* s = malloc(sizeof(LogState));
    memset(s, 0, sizeof(LogState));
    s->mutex = furi_mutex_alloc(FuriMutexTypeNormal);

    FuriMessageQueue* q = furi_message_queue_alloc(8, sizeof(InputEvent));
    ViewPort* vp = view_port_alloc();
    view_port_draw_callback_set(vp, draw_cb, s);
    view_port_input_callback_set(vp, input_cb, q);
    Gui* gui = furi_record_open(RECORD_GUI);
    gui_add_view_port(gui, vp, GuiLayerFullscreen);

    Storage* storage = furi_record_open(RECORD_STORAGE);
    storage_common_mkdir(storage, "/ext/apps_data");
    storage_common_mkdir(storage, LOG_DIR);

    read_now(s);
    view_port_update(vp);

    InputEvent e;
    uint32_t last = furi_get_tick();
    bool running = true;
    while(running) {
        if(furi_message_queue_get(q, &e, 200) == FuriStatusOk && e.type == InputTypePress) {
            if(e.key == InputKeyOk) {
                furi_mutex_acquire(s->mutex, FuriWaitForever);
                s->logging = !s->logging;
                furi_mutex_release(s->mutex);
            } else if(e.key == InputKeyBack) {
                running = false;
            }
        }

        read_now(s);

        if(s->logging && (furi_get_tick() - last) >= SAMPLE_MS) {
            last = furi_get_tick();
            log_row(storage, s);
            furi_mutex_acquire(s->mutex, FuriWaitForever);
            push_hist(s, s->pct);
            s->samples++;
            furi_mutex_release(s->mutex);
        }
        view_port_update(vp);
    }

    furi_record_close(RECORD_STORAGE);
    gui_remove_view_port(gui, vp);
    furi_record_close(RECORD_GUI);
    view_port_free(vp);
    furi_message_queue_free(q);
    furi_mutex_free(s->mutex);
    free(s);
    return 0;
}
