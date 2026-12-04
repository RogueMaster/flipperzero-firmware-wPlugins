#include <furi.h>
#include <furi_hal.h>

#include <gui/gui.h>
#include <input/input.h>
#include <stdlib.h>
#include <storage/storage.h>
#include <lib/toolbox/saved_struct.h>
#include "spectrum_analyzer.h"

#include <lib/drivers/cc1101_regs.h>
#include "spectrum_analyzer_worker.h"

#define SPECTRUM_ANALYZER_SETTINGS_PATH    APP_DATA_PATH("spectrum_analyzer.save")
#define SPECTRUM_ANALYZER_SETTINGS_MAGIC   (0x5A)
#define SPECTRUM_ANALYZER_SETTINGS_VERSION (1)

typedef struct {
    uint32_t center_freq;
    uint8_t width;
    uint8_t modulation;
    uint8_t vscroll;
} SpectrumAnalyzerSettings;

typedef struct {
    uint32_t center_freq;
    uint8_t width;
    uint8_t modulation;
    uint8_t band;
    uint8_t vscroll;

    uint32_t channel0_frequency;
    uint32_t spacing;

    bool mode_change;
    bool modulation_change;
    uint32_t overlay_until; /* tick at which the mode/modulation overlay ends */
    uint32_t generation; /* worker parameter generation currently displayed */

    float max_rssi;
    uint8_t max_rssi_dec;
    uint8_t max_rssi_channel;

    float last_peak_rssi;
    uint32_t last_peak_frequency;

    uint8_t channel_ss[NUM_CHANNELS];
} SpectrumAnalyzerModel;

typedef struct {
    SpectrumAnalyzerModel* model;
    FuriMutex* model_mutex;

    FuriMessageQueue* event_queue;

    ViewPort* view_port;
    Gui* gui;

    SpectrumAnalyzerWorker* worker;
} SpectrumAnalyzer;

void spectrum_analyzer_draw_scale(Canvas* canvas, const SpectrumAnalyzerModel* model) {
    // Draw line
    canvas_draw_line(
        canvas, FREQ_START_X, FREQ_BOTTOM_Y, FREQ_START_X + FREQ_LENGTH_X, FREQ_BOTTOM_Y);
    // Draw minor scale
    for(int i = FREQ_START_X; i < FREQ_START_X + FREQ_LENGTH_X; i += 5) {
        canvas_draw_line(canvas, i, FREQ_BOTTOM_Y, i, FREQ_BOTTOM_Y + 2);
    }
    // Draw major scale
    for(int i = FREQ_START_X; i < FREQ_START_X + FREQ_LENGTH_X; i += 25) {
        canvas_draw_line(canvas, i, FREQ_BOTTOM_Y, i, FREQ_BOTTOM_Y + 4);
    }

    // Draw scale tags
    uint32_t tag_left = 0;
    uint32_t tag_center = 0;
    uint32_t tag_right = 0;
    char temp_str[18];

    tag_center = model->center_freq;

    switch(model->width) {
    case NARROW:
        tag_left = model->center_freq - 2000;
        tag_right = model->center_freq + 2000;
        break;
    case ULTRANARROW:
        tag_left = model->center_freq - 1000;
        tag_right = model->center_freq + 1000;
        break;
    case PRECISE:
        tag_left = model->center_freq - 200;
        tag_right = model->center_freq + 200;
        break;
    case ULTRAWIDE:
        tag_left = model->center_freq - 40000;
        tag_right = model->center_freq + 40000;
        break;
    default:
        tag_left = model->center_freq - 10000;
        tag_right = model->center_freq + 10000;
    }

    canvas_set_font(canvas, FontSecondary);
    switch(model->width) {
    case PRECISE:
    case ULTRANARROW:
        snprintf(temp_str, 18, "%.1f", ((double)tag_left) / 1000);
        canvas_draw_str_aligned(canvas, FREQ_START_X, 63, AlignCenter, AlignBottom, temp_str);
        snprintf(temp_str, 18, "%.1f", ((double)tag_center) / 1000);
        canvas_draw_str_aligned(canvas, CENTER_CHANNEL, 63, AlignCenter, AlignBottom, temp_str);
        snprintf(temp_str, 18, "%.1f", ((double)tag_right) / 1000);
        canvas_draw_str_aligned(
            canvas, FREQ_START_X + 2 * FREQ_HALF_SPAN_PX, 63, AlignCenter, AlignBottom, temp_str);
        break;
    default:
        snprintf(temp_str, 18, "%lu", tag_left / 1000);
        canvas_draw_str_aligned(canvas, FREQ_START_X, 63, AlignCenter, AlignBottom, temp_str);
        snprintf(temp_str, 18, "%lu", tag_center / 1000);
        canvas_draw_str_aligned(canvas, CENTER_CHANNEL, 63, AlignCenter, AlignBottom, temp_str);
        snprintf(temp_str, 18, "%lu", tag_right / 1000);
        canvas_draw_str_aligned(
            canvas, FREQ_START_X + 2 * FREQ_HALF_SPAN_PX, 63, AlignCenter, AlignBottom, temp_str);
    }
}

/* bar height in pixels for a trace value, clamped to the plot area */
static uint8_t spectrum_analyzer_bar_height(uint8_t ss, uint8_t vscroll) {
    // Compress height to max of 64 values (255>>2)
    int32_t s = ((int32_t)ss - (int32_t)vscroll) >> 2;
    if(s < 0) s = 0;
    if(s > FREQ_BOTTOM_Y) s = FREQ_BOTTOM_Y;
    return (uint8_t)s;
}

static void spectrum_analyzer_render_callback(Canvas* const canvas, void* ctx) {
    SpectrumAnalyzer* spectrum_analyzer = ctx;
    // The model is only held for short copies now, so locking here is safe and
    // avoids drawing a half-updated trace
    furi_check(
        furi_mutex_acquire(spectrum_analyzer->model_mutex, FuriWaitForever) == FuriStatusOk);

    SpectrumAnalyzerModel* model = spectrum_analyzer->model;

    spectrum_analyzer_draw_scale(canvas, model);

    // One channel per column; column CENTER_CHANNEL is the center frequency
    for(uint8_t column = 0; column < NUM_CHANNELS; column++) {
        uint8_t ss = model->channel_ss[column];
        if(ss == RSSI_DEC_NO_DATA) continue; // not tunable: leave the column empty

        uint8_t y = FREQ_BOTTOM_Y - spectrum_analyzer_bar_height(ss, model->vscroll);

        // Draw each bar
        canvas_draw_line(canvas, column, FREQ_BOTTOM_Y, column, y);
    }

    if(model->mode_change) {
        char temp_mode_str[12];
        switch(model->width) {
        case NARROW:
            strncpy(temp_mode_str, "NARROW", 12);
            break;
        case ULTRANARROW:
            strncpy(temp_mode_str, "ULTRANARROW", 12);
            break;
        case PRECISE:
            strncpy(temp_mode_str, "PRECISE", 12);
            break;
        case ULTRAWIDE:
            strncpy(temp_mode_str, "ULTRAWIDE", 12);
            break;
        default:
            strncpy(temp_mode_str, "WIDE", 12);
            break;
        }

        // Current mode label
        char tmp_str[21];
        snprintf(tmp_str, 21, "Mode: %s", temp_mode_str);
        canvas_draw_str_aligned(canvas, 127, 4, AlignRight, AlignTop, tmp_str);
    }

    if(model->modulation_change) {
        char temp_mod_str[12];
        switch(model->modulation) {
        case NARROW_MODULATION:
            strncpy(temp_mod_str, "NARROW", 12);
            break;
        default:
            strncpy(temp_mod_str, "DEFAULT", 12);
            break;
        }

        // Current modulation label
        char tmp_str[27];
        snprintf(tmp_str, 27, "Modulation: %s", temp_mod_str);
        canvas_draw_str_aligned(canvas, 127, 4, AlignRight, AlignTop, tmp_str);
    }

    // Draw cross on the current peak
    if(model->max_rssi > PEAK_THRESHOLD) {
        int16_t max_y =
            FREQ_BOTTOM_Y - spectrum_analyzer_bar_height(model->max_rssi_dec, model->vscroll);

        // Cross
        int16_t x1, x2, y1, y2;
        x1 = model->max_rssi_channel - 2;
        if(x1 < 0) x1 = 0;
        y1 = max_y - 2;
        if(y1 < 0) y1 = 0;
        x2 = model->max_rssi_channel + 2;
        if(x2 > 127) x2 = 127;
        y2 = max_y + 2;
        if(y2 > 63) y2 = 63;
        canvas_draw_line(canvas, x1, y1, x2, y2);

        x1 = model->max_rssi_channel + 2;
        if(x1 > 127) x1 = 127;
        y1 = max_y - 2;
        if(y1 < 0) y1 = 0;
        x2 = model->max_rssi_channel - 2;
        if(x2 < 0) x2 = 0;
        y2 = max_y + 2;
        if(y2 > 63) y2 = 63;
        canvas_draw_line(canvas, (uint8_t)x1, (uint8_t)y1, (uint8_t)x2, (uint8_t)y2);
    }

    // Peak label: latched, so it survives after the signal is gone; hidden
    // while the mode/modulation overlay occupies the top-right corner
    if((model->last_peak_rssi > PEAK_THRESHOLD) && !model->mode_change &&
       !model->modulation_change) {
        // The interpolated peak is accurate well below 10 kHz in the narrow
        // modes: show 1 kHz resolution there, as long as the label still fits
        bool fine = (model->width == NARROW) || (model->width == ULTRANARROW) ||
                    (model->width == PRECISE);
        char temp_str[36];
        for(uint8_t attempt = 0; attempt < 2; attempt++) {
            snprintf(
                temp_str,
                36,
                fine ? "%s: %3.3f Mhz %3.1f dbm" : "%s: %3.2f Mhz %3.1f dbm",
                (model->max_rssi > PEAK_THRESHOLD) ? "Peak" : "Last",
                ((double)model->last_peak_frequency / 1000000),
                (double)model->last_peak_rssi);
            if(!fine || canvas_string_width(canvas, temp_str) <= 128) break;
            fine = false;
        }
        canvas_draw_str_aligned(canvas, 127, 0, AlignRight, AlignTop, temp_str);
    }

    furi_mutex_release(spectrum_analyzer->model_mutex);

    // FURI_LOG_D("Spectrum", "model->vscroll %u", model->vscroll);
}

static void spectrum_analyzer_input_callback(InputEvent* input_event, void* ctx) {
    SpectrumAnalyzer* spectrum_analyzer = ctx;
    // Handle short and long presses
    if(input_event->type == InputTypeShort || input_event->type == InputTypeLong) {
        furi_message_queue_put(spectrum_analyzer->event_queue, input_event, FuriWaitForever);
    }
}

static void spectrum_analyzer_worker_callback(const SpectrumAnalyzerSweep* sweep, void* context) {
    SpectrumAnalyzer* spectrum_analyzer = context;
    furi_check(
        furi_mutex_acquire(spectrum_analyzer->model_mutex, FuriWaitForever) == FuriStatusOk);

    SpectrumAnalyzerModel* model = (SpectrumAnalyzerModel*)spectrum_analyzer->model;

    // Sweep measured with settings that have changed in the meantime: drop it
    if(sweep->generation != model->generation) {
        furi_mutex_release(spectrum_analyzer->model_mutex);
        return;
    }

    memcpy(model->channel_ss, sweep->channel_ss, sizeof(uint8_t) * NUM_CHANNELS);
    model->max_rssi = sweep->peak_rssi;
    model->max_rssi_dec = sweep->peak_dec;
    model->max_rssi_channel = sweep->peak_channel;

    // Latch the interpolated peak with the absolute frequency (Hz) the worker
    // measured it at, so the held label stays correct after the view is retuned
    if(sweep->peak_rssi > PEAK_THRESHOLD) {
        model->last_peak_rssi = sweep->peak_rssi;
        model->last_peak_frequency = sweep->peak_frequency;
    }

    furi_mutex_release(spectrum_analyzer->model_mutex);
    view_port_update(spectrum_analyzer->view_port);
}

void spectrum_analyzer_calculate_frequencies(SpectrumAnalyzerModel* model) {
    uint8_t new_band;
    uint32_t min_hz;
    uint32_t max_hz;
    uint32_t margin;
    uint32_t step;
    uint32_t upper_limit;
    uint32_t lower_limit;
    uint32_t next_up;
    uint32_t next_down;
    uint8_t next_band_up;
    uint8_t next_band_down;

    switch(model->width) {
    case NARROW:
        margin = NARROW_MARGIN;
        step = NARROW_STEP;
        model->spacing = NARROW_SPACING;
        break;
    case ULTRANARROW:
        margin = ULTRANARROW_MARGIN;
        step = ULTRANARROW_STEP;
        model->spacing = ULTRANARROW_SPACING;
        break;
    case PRECISE:
        margin = PRECISE_MARGIN;
        step = PRECISE_STEP;
        model->spacing = PRECISE_SPACING;
        break;
    case ULTRAWIDE:
        margin = ULTRAWIDE_MARGIN;
        step = ULTRAWIDE_STEP;
        model->spacing = ULTRAWIDE_SPACING;
        /* nearest 20 MHz step */
        model->center_freq = ((model->center_freq + 10000) / 20000) * 20000;
        break;
    default:
        margin = WIDE_MARGIN;
        step = WIDE_STEP;
        model->spacing = WIDE_SPACING;
        /* nearest 5 MHz step */
        model->center_freq = ((model->center_freq + 2000) / 5000) * 5000;
        break;
    }

    /* handle cases near edges of bands */
    if(model->center_freq > EDGE_900) {
        new_band = BAND_900;
        upper_limit = UPPER(MAX_900, margin, step);
        lower_limit = LOWER(MIN_900, margin, step);
        next_up = LOWER(MIN_300, margin, step);
        next_down = UPPER(MAX_400, margin, step);
        next_band_up = BAND_300;
        next_band_down = BAND_400;
    } else if(model->center_freq > EDGE_400) {
        new_band = BAND_400;
        upper_limit = UPPER(MAX_400, margin, step);
        lower_limit = LOWER(MIN_400, margin, step);
        next_up = LOWER(MIN_900, margin, step);
        next_down = UPPER(MAX_300, margin, step);
        next_band_up = BAND_900;
        next_band_down = BAND_300;
    } else {
        new_band = BAND_300;
        upper_limit = UPPER(MAX_300, margin, step);
        lower_limit = LOWER(MIN_300, margin, step);
        next_up = LOWER(MIN_400, margin, step);
        next_down = UPPER(MAX_900, margin, step);
        next_band_up = BAND_400;
        next_band_down = BAND_900;
    }

    if(model->center_freq > upper_limit) {
        model->center_freq = upper_limit;
        if(new_band == model->band) {
            new_band = next_band_up;
            model->center_freq = next_up;
        }
    } else if(model->center_freq < lower_limit) {
        model->center_freq = lower_limit;
        if(new_band == model->band) {
            new_band = next_band_down;
            model->center_freq = next_down;
        }
    }

    model->band = new_band;
    /* doing everything in Hz from here on */
    switch(model->band) {
    case BAND_400:
        min_hz = MIN_400 * 1000;
        max_hz = MAX_400 * 1000;
        break;
    case BAND_300:
        min_hz = MIN_300 * 1000;
        max_hz = MAX_300 * 1000;
        break;
    default:
        min_hz = MIN_900 * 1000;
        max_hz = MAX_900 * 1000;
        break;
    }

    // Column CENTER_CHANNEL is exactly the center frequency, and with
    // spacing = span / 100 the columns under the left/right labels are
    // exactly center -/+ span/2 (the old formula shifted the trace by one
    // channel and its 196 kHz spacing did not match the 200 kHz/px scale)
    model->channel0_frequency = model->center_freq * 1000 - (model->spacing * CENTER_CHANNEL);

    // Old trace belongs to the previous view: clear it until the next sweep
    memset(model->channel_ss, RSSI_DEC_NO_DATA, sizeof(model->channel_ss));
    model->max_rssi = -200.0;
    model->max_rssi_dec = 0;

    FURI_LOG_D("Spectrum", "setup_frequencies - max_hz: %lu - min_hz: %lu", max_hz, min_hz);
    FURI_LOG_D("Spectrum", "center_freq: %lu", model->center_freq);
    FURI_LOG_D(
        "Spectrum",
        "ch[0]: %lu - ch[%u]: %lu",
        model->channel0_frequency,
        NUM_CHANNELS - 1,
        model->channel0_frequency + ((NUM_CHANNELS - 1) * model->spacing));
}

static void spectrum_analyzer_load_settings(SpectrumAnalyzerModel* model) {
    SpectrumAnalyzerSettings settings = {0};
    if(!saved_struct_load(
           SPECTRUM_ANALYZER_SETTINGS_PATH,
           &settings,
           sizeof(settings),
           SPECTRUM_ANALYZER_SETTINGS_MAGIC,
           SPECTRUM_ANALYZER_SETTINGS_VERSION)) {
        return;
    }

    // If any saved value is out of range, discard the whole file and keep
    // all defaults
    if((settings.center_freq < MIN_300) || (settings.center_freq > MAX_900) ||
       (settings.width > PRECISE) || (settings.modulation > NARROW_MODULATION) ||
       (settings.vscroll > MAX_VSCROLL)) {
        FURI_LOG_W("Spectrum", "Discarding out-of-range saved settings");
        return;
    }

    model->center_freq = settings.center_freq;
    model->width = settings.width;
    model->modulation = settings.modulation;
    model->vscroll = settings.vscroll;
}

static void spectrum_analyzer_save_settings(const SpectrumAnalyzerModel* model) {
    SpectrumAnalyzerSettings settings = {
        .center_freq = model->center_freq,
        .width = model->width,
        .modulation = model->modulation,
        .vscroll = model->vscroll,
    };

    saved_struct_save(
        SPECTRUM_ANALYZER_SETTINGS_PATH,
        &settings,
        sizeof(settings),
        SPECTRUM_ANALYZER_SETTINGS_MAGIC,
        SPECTRUM_ANALYZER_SETTINGS_VERSION);
}

SpectrumAnalyzer* spectrum_analyzer_alloc() {
    SpectrumAnalyzer* instance = malloc(sizeof(SpectrumAnalyzer));
    instance->model = malloc(sizeof(SpectrumAnalyzerModel));

    SpectrumAnalyzerModel* model = instance->model;

    memset(model, 0, sizeof(SpectrumAnalyzerModel));
    model->max_rssi_dec = 0;
    model->max_rssi_channel = 0;
    model->max_rssi = PEAK_THRESHOLD - 1; // Should initializar to < PEAK_THRESHOLD
    model->last_peak_rssi = PEAK_THRESHOLD - 1;
    model->last_peak_frequency = 0;

    model->center_freq = DEFAULT_FREQ;
    model->width = WIDE;
    model->modulation = DEFAULT_MODULATION;
    model->band = BAND_400;

    model->vscroll = DEFAULT_VSCROLL;

    spectrum_analyzer_load_settings(model);

    instance->model_mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    instance->event_queue = furi_message_queue_alloc(8, sizeof(InputEvent));

    instance->worker = spectrum_analyzer_worker_alloc();

    spectrum_analyzer_worker_set_callback(
        instance->worker, spectrum_analyzer_worker_callback, instance);

    // Set system callbacks
    instance->view_port = view_port_alloc();
    view_port_draw_callback_set(instance->view_port, spectrum_analyzer_render_callback, instance);
    view_port_input_callback_set(instance->view_port, spectrum_analyzer_input_callback, instance);

    // Open GUI and register view_port
    instance->gui = furi_record_open(RECORD_GUI);
    gui_add_view_port(instance->gui, instance->view_port, GuiLayerFullscreen);

    return instance;
}

void spectrum_analyzer_free(SpectrumAnalyzer* instance) {
    // view_port_enabled_set(view_port, false);
    gui_remove_view_port(instance->gui, instance->view_port);
    furi_record_close(RECORD_GUI);
    view_port_free(instance->view_port);

    spectrum_analyzer_worker_free(instance->worker);

    furi_message_queue_free(instance->event_queue);

    furi_mutex_free(instance->model_mutex);

    free(instance->model);
    free(instance);
}

/* How long the "Mode:" / "Modulation:" overlay stays on screen */
#define OVERLAY_DURATION_MS 1000
/* Input poll timeout, used to expire the overlay without blocking */
#define INPUT_POLL_MS       100

static void spectrum_analyzer_apply_frequencies(SpectrumAnalyzer* spectrum_analyzer) {
    SpectrumAnalyzerModel* model = spectrum_analyzer->model;
    spectrum_analyzer_calculate_frequencies(model);
    model->generation = spectrum_analyzer_worker_set_frequencies(
        spectrum_analyzer->worker, model->channel0_frequency, model->spacing, model->width);
}

int32_t spectrum_analyzer_app(void* p) {
    UNUSED(p);

    SpectrumAnalyzer* spectrum_analyzer = spectrum_analyzer_alloc();
    InputEvent input;

    furi_hal_power_suppress_charge_enter();

    FURI_LOG_D("Spectrum", "Main Loop - Starting worker");

    // Configure first, then start: the very first sweep already uses the
    // restored view instead of uninitialized parameters
    spectrum_analyzer_apply_frequencies(spectrum_analyzer);
    spectrum_analyzer->model->generation = spectrum_analyzer_worker_set_modulation(
        spectrum_analyzer->worker, spectrum_analyzer->model->modulation);
    spectrum_analyzer_worker_start(spectrum_analyzer->worker);

    FURI_LOG_D("Spectrum", "Main Loop - Wait on queue");

    bool exit_loop = false;
    while(!exit_loop) {
        FuriStatus status = furi_message_queue_get(
            spectrum_analyzer->event_queue, &input, furi_ms_to_ticks(INPUT_POLL_MS));

        furi_check(
            furi_mutex_acquire(spectrum_analyzer->model_mutex, FuriWaitForever) == FuriStatusOk);

        SpectrumAnalyzerModel* model = spectrum_analyzer->model;
        bool redraw = false;

        // Expire the overlay without ever sleeping while holding the model
        // (the old 1 s delay inside the lock froze both drawing and sweeping)
        if((model->mode_change || model->modulation_change) &&
           (int32_t)(furi_get_tick() - model->overlay_until) >= 0) {
            model->mode_change = false;
            model->modulation_change = false;
            redraw = true;
        }

        if(status == FuriStatusOk) {
            FURI_LOG_D("Spectrum", "Main Loop - Input: %u", input.key);

            uint8_t vstep = VERTICAL_SHORT_STEP;
            uint32_t hstep;

            switch(model->width) {
            case NARROW:
                hstep = NARROW_STEP;
                break;
            case ULTRANARROW:
                hstep = ULTRANARROW_STEP;
                break;
            case ULTRAWIDE:
                hstep = ULTRAWIDE_STEP;
                break;
            case PRECISE:
                hstep = PRECISE_STEP;
                break;
            default:
                hstep = WIDE_STEP;
                break;
            }

            redraw = true;

            switch(input.type) {
            case InputTypeShort:
                switch(input.key) {
                case InputKeyUp:
                    model->vscroll = MAX(model->vscroll - vstep, MIN_VSCROLL);
                    break;
                case InputKeyDown:
                    model->vscroll = MIN(model->vscroll + vstep, MAX_VSCROLL);
                    break;
                case InputKeyRight:
                    model->center_freq += hstep;
                    spectrum_analyzer_apply_frequencies(spectrum_analyzer);
                    break;
                case InputKeyLeft:
                    model->center_freq -= hstep;
                    spectrum_analyzer_apply_frequencies(spectrum_analyzer);
                    break;
                case InputKeyOk:
                    switch(model->width) {
                    case WIDE:
                        model->width = NARROW;
                        break;
                    case NARROW:
                        model->width = ULTRANARROW;
                        break;
                    case ULTRANARROW:
                        model->width = PRECISE;
                        break;
                    case PRECISE:
                        model->width = ULTRAWIDE;
                        break;
                    case ULTRAWIDE:
                    default:
                        model->width = WIDE;
                        break;
                    }

                    model->mode_change = true;
                    model->modulation_change = false;
                    model->overlay_until = furi_get_tick() + furi_ms_to_ticks(OVERLAY_DURATION_MS);

                    spectrum_analyzer_apply_frequencies(spectrum_analyzer);
                    break;
                case InputKeyBack:
                    exit_loop = true;
                    break;
                default:
                    break;
                }
                break;
            case InputTypeLong:
                switch(input.key) {
                case InputKeyOk:
                    switch(model->modulation) {
                    case NARROW_MODULATION:
                        model->modulation = DEFAULT_MODULATION;
                        break;
                    case DEFAULT_MODULATION:
                    default:
                        model->modulation = NARROW_MODULATION;
                        break;
                    }

                    model->modulation_change = true;
                    model->mode_change = false;
                    model->overlay_until = furi_get_tick() + furi_ms_to_ticks(OVERLAY_DURATION_MS);

                    // Trace measured with the previous RBW/AGC is no longer valid
                    memset(model->channel_ss, RSSI_DEC_NO_DATA, sizeof(model->channel_ss));
                    model->max_rssi = -200.0;
                    model->max_rssi_dec = 0;

                    model->generation = spectrum_analyzer_worker_set_modulation(
                        spectrum_analyzer->worker, model->modulation);
                    break;
                default:
                    break;
                }
                break;
            default:
                break;
            }
        }

        furi_mutex_release(spectrum_analyzer->model_mutex);
        if(redraw) view_port_update(spectrum_analyzer->view_port);
    }

    spectrum_analyzer_worker_stop(spectrum_analyzer->worker);

    spectrum_analyzer_save_settings(spectrum_analyzer->model);

    furi_hal_power_suppress_charge_exit();

    spectrum_analyzer_free(spectrum_analyzer);

    return 0;
}
