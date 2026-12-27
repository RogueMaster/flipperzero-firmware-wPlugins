// SPDX-License-Identifier: GPL-3.0-only
#include "mt_view_band.h"
#include "mt_link.h"
#include "mt_view_header.h"

#include <dolphin/dolphin.h>

#include <furi_hal_subghz.h>
#include <lib/subghz/devices/cc1101_configs.h>

#define TAG "MtBand"

#define MT_BAND_MAX_BINS      112
// What the graph spans, bottom to top.
#define MT_BAND_FLOOR_DBM     (-110)
#define MT_BAND_TOP_DBM       (-50)
#define MT_BAND_GRAPH_TOP     15
#define MT_BAND_GRAPH_BOTTOM  51
// The radio this app talks to is a hand's width away and far louder than anything on
// the band: a sweep with a reading this strong caught it transmitting, and is thrown
// away. Something that strong for this long is not it, and is shown after all.
#define MT_BAND_OWN_TX_DBM    (-40)
#define MT_BAND_OWN_TX_MAX_MS 8000
// After the app itself hands the radio something to send, it will be sending.
#define MT_BAND_AFTER_SEND_MS 4000
#define MT_BAND_SETTLE_MS     3 // tuned and listening, before the reading
#define MT_BAND_FLAG_STOP     (1 << 8)

typedef struct {
    const char* name;
    uint32_t first_hz; // the center of the first bin
    uint32_t step_hz;
    uint8_t bins;
    bool slots; // a bin is one LoRa frequency slot (at 250 kHz), numbered from 1
} MtBand;

static const MtBand mt_bands[] = {
    // US: 104 slots of 250 kHz, the first centered 125 kHz up from 902 MHz.
    {"902-928", 902125000, 250000, 104, true},
    // EU: 7 MHz in sixteenths of a megahertz.
    {"863-870", 863031250, 62500, 112, false},
};

struct MtViewBand {
    View* view;
    MtModel* model;
    FuriThread* thread;
    MtViewBandRadioCallback radio_cb;
    void* radio_ctx;
    volatile uint8_t band; // index in mt_bands; the thread sweeps it
    volatile bool reset; // the thread starts its averages afresh
};

typedef struct {
    uint8_t band;
    uint8_t cursor; // a bin
    bool have; // a sweep is in
    bool waiting; // the last sweeps were thrown away: the radio beside us is sending
    int8_t now[MT_BAND_MAX_BINS]; // dBm, averaged over the last few sweeps
    int8_t peak[MT_BAND_MAX_BINS]; // the strongest seen, slowly falling
} MtViewBandModel;

static int32_t mt_view_band_y(int8_t dbm) {
    int32_t v = dbm;
    if(v < MT_BAND_FLOOR_DBM) v = MT_BAND_FLOOR_DBM;
    if(v > MT_BAND_TOP_DBM) v = MT_BAND_TOP_DBM;
    return MT_BAND_GRAPH_BOTTOM - (v - MT_BAND_FLOOR_DBM) *
                                      (MT_BAND_GRAPH_BOTTOM - MT_BAND_GRAPH_TOP) /
                                      (MT_BAND_TOP_DBM - MT_BAND_FLOOR_DBM);
}

static void mt_view_band_draw(Canvas* canvas, void* _model) {
    MtViewBandModel* vm = _model;
    const MtBand* band = &mt_bands[vm->band];
    char line[40];

    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);
    mt_view_header_draw(canvas, band->name, vm->waiting ? "radio is sending" : "MHz");

    int32_t x0 = (128 - band->bins) / 2;
    if(!vm->have) {
        canvas_draw_str(canvas, 0, 30, vm->waiting ? "Waiting for the radio" : "Listening...");
        if(vm->waiting) canvas_draw_str(canvas, 0, 40, "beside it to stop sending.");
        return;
    }
    for(uint8_t i = 0; i < band->bins; i++) {
        int32_t y = mt_view_band_y(vm->now[i]);
        canvas_draw_line(canvas, x0 + i, MT_BAND_GRAPH_BOTTOM, x0 + i, y);
        canvas_draw_dot(canvas, x0 + i, mt_view_band_y(vm->peak[i]));
    }
    // The cursor: a tick above the graph and one below, and what is under it.
    uint8_t c = vm->cursor < band->bins ? vm->cursor : band->bins - 1;
    canvas_draw_line(canvas, x0 + c, MT_BAND_GRAPH_TOP - 2, x0 + c, MT_BAND_GRAPH_TOP - 1);
    canvas_draw_line(
        canvas, x0 + c - 1, MT_BAND_GRAPH_BOTTOM + 2, x0 + c + 1, MT_BAND_GRAPH_BOTTOM + 2);
    canvas_draw_dot(canvas, x0 + c, MT_BAND_GRAPH_BOTTOM + 1);

    uint32_t khz = (band->first_hz + (uint32_t)c * band->step_hz + 500) / 1000;
    size_t n =
        snprintf(line, sizeof(line), "%lu.%03lu  %d dBm", khz / 1000, khz % 1000, vm->now[c]);
    if(band->slots) snprintf(line + n, sizeof(line) - n, "  slot %u", c + 1);
    canvas_draw_str(canvas, 0, 63, line);
}

static bool mt_view_band_input(InputEvent* event, void* context) {
    MtViewBand* v = context;
    bool step = event->type == InputTypeShort || event->type == InputTypeRepeat;
    if(step && (event->key == InputKeyLeft || event->key == InputKeyRight)) {
        with_view_model(
            v->view,
            MtViewBandModel * vm,
            {
                uint8_t bins = mt_bands[vm->band].bins;
                vm->cursor = event->key == InputKeyLeft ? (vm->cursor + bins - 1) % bins :
                                                          (vm->cursor + 1) % bins;
            },
            true);
        return true;
    }
    if(event->key == InputKeyOk && event->type == InputTypeShort) {
        v->reset = true; // the peaks start again
        return true;
    }
    if(event->key == InputKeyOk && event->type == InputTypeLong) {
        // The other band.
        uint8_t next = (uint8_t)((v->band + 1) % COUNT_OF(mt_bands));
        v->band = next;
        v->reset = true;
        with_view_model(
            v->view,
            MtViewBandModel * vm,
            {
                vm->band = next;
                vm->have = false;
                vm->cursor = mt_bands[next].bins / 2;
            },
            true);
        return true;
    }
    return false;
}

static bool mt_view_band_stopping(uint32_t ms) {
    uint32_t flags = furi_thread_flags_wait(MT_BAND_FLAG_STOP, FuriFlagWaitAny, ms);
    return !(flags & FuriFlagError) && (flags & MT_BAND_FLAG_STOP);
}

static int32_t mt_view_band_thread(void* context) {
    MtViewBand* v = context;
    int8_t* sweep = malloc(MT_BAND_MAX_BINS);
    int16_t* sum = malloc(MT_BAND_MAX_BINS * sizeof(int16_t)); // the average, times 4
    int8_t* peak = malloc(MT_BAND_MAX_BINS);
    bool have = false;
    uint32_t blocked_since = 0;

    furi_hal_subghz_reset();
    furi_hal_subghz_idle();
    furi_hal_subghz_load_custom_preset(subghz_device_cc1101_preset_ook_270khz_async_regs);

    while(true) {
        uint8_t band_index = v->band;
        const MtBand* band = &mt_bands[band_index];
        if(v->reset) {
            v->reset = false;
            have = false;
        }

        // Not while the radio is sending something this app just gave it.
        mt_model_lock(v->model);
        uint32_t sent = v->model->last_mesh_tx_tick;
        mt_model_unlock(v->model);
        bool after_send = sent && furi_get_tick() - sent < furi_ms_to_ticks(MT_BAND_AFTER_SEND_MS);

        bool own_tx = false;
        bool stop = false;
        for(uint8_t i = 0; i < band->bins && !after_send && !stop; i++) {
            furi_hal_subghz_idle();
            furi_hal_subghz_set_frequency_and_path(band->first_hz + (uint32_t)i * band->step_hz);
            furi_hal_subghz_rx();
            stop = mt_view_band_stopping(MT_BAND_SETTLE_MS);
            float rssi = furi_hal_subghz_get_rssi();
            sweep[i] = rssi < -127 ? -127 : rssi > 0 ? 0 : (int8_t)rssi;
            if(sweep[i] > MT_BAND_OWN_TX_DBM) own_tx = true;
        }
        furi_hal_subghz_idle();
        if(stop) break;

        uint32_t now = furi_get_tick();
        bool waiting = false;
        if(own_tx || after_send) {
            if(!blocked_since) blocked_since = now;
            // A sweep with the radio's own transmission in it says nothing about the band.
            waiting = after_send || now - blocked_since < furi_ms_to_ticks(MT_BAND_OWN_TX_MAX_MS);
        } else {
            blocked_since = 0;
        }
        if(!waiting) {
            for(uint8_t i = 0; i < band->bins; i++) {
                if(!have) {
                    sum[i] = (int16_t)(sweep[i] * 4);
                    peak[i] = sweep[i];
                } else {
                    sum[i] = (int16_t)(sum[i] - sum[i] / 4 + sweep[i]);
                    // The peak holds, and comes down a dB a sweep.
                    peak[i] = sweep[i] > peak[i] - 1 ? sweep[i] : (int8_t)(peak[i] - 1);
                }
            }
            have = true;
        }
        with_view_model(
            v->view,
            MtViewBandModel * vm,
            {
                if(vm->band == band_index) {
                    vm->waiting = waiting;
                    if(have && !v->reset) {
                        vm->have = true;
                        for(uint8_t i = 0; i < band->bins; i++) {
                            vm->now[i] = (int8_t)(sum[i] / 4);
                            vm->peak[i] = peak[i];
                        }
                    }
                }
            },
            true);
        if(mt_view_band_stopping(waiting ? 300 : 20)) break;
    }

    furi_hal_subghz_idle();
    furi_hal_subghz_sleep();
    free(peak);
    free(sum);
    free(sweep);
    return 0;
}

// Which band the radio is set for: LoRaConfig.region (field 7), EU_868 = 3.
static uint8_t mt_view_band_of_radio(MtModel* m) {
    MtPbReader r = {m->lora, m->lora + m->lora_len};
    MtPbReader bytes;
    uint32_t number;
    uint8_t wire;
    uint64_t value;
    while(r.p < r.end && mt_pb_read_field(&r, &number, &wire, &value, &bytes)) {
        if(number == 7 && wire == 0) return value == 3 ? 1 : 0;
    }
    return 0;
}

static void mt_view_band_enter(void* context) {
    MtViewBand* v = context;
    mt_model_lock(v->model);
    uint8_t band = mt_view_band_of_radio(v->model);
    mt_model_unlock(v->model);
    v->band = band;
    v->reset = true;
    with_view_model(
        v->view,
        MtViewBandModel * vm,
        {
            vm->band = band;
            vm->have = false;
            vm->waiting = false;
            vm->cursor = mt_bands[band].bins / 2;
        },
        true);
    if(v->radio_cb) v->radio_cb(v->radio_ctx, true);
    dolphin_deed(DolphinDeedSubGhzFrequencyAnalyzer);
    v->thread = furi_thread_alloc_ex("MtBand", 2 * 1024, mt_view_band_thread, v);
    furi_thread_start(v->thread);
}

static void mt_view_band_exit(void* context) {
    MtViewBand* v = context;
    if(!v->thread) return;
    furi_thread_flags_set(furi_thread_get_id(v->thread), MT_BAND_FLAG_STOP);
    furi_thread_join(v->thread);
    furi_thread_free(v->thread);
    v->thread = NULL;
    if(v->radio_cb) v->radio_cb(v->radio_ctx, false);
}

void mt_view_band_set_radio_callback(
    MtViewBand* v,
    MtViewBandRadioCallback callback,
    void* context) {
    v->radio_cb = callback;
    v->radio_ctx = context;
}

MtViewBand* mt_view_band_alloc(MtModel* model) {
    MtViewBand* v = malloc(sizeof(MtViewBand));
    memset(v, 0, sizeof(MtViewBand));
    v->model = model;
    v->view = view_alloc();
    view_allocate_model(v->view, ViewModelTypeLocking, sizeof(MtViewBandModel));
    with_view_model(
        v->view, MtViewBandModel * vm, { memset(vm, 0, sizeof(MtViewBandModel)); }, false);
    view_set_context(v->view, v);
    view_set_draw_callback(v->view, mt_view_band_draw);
    view_set_input_callback(v->view, mt_view_band_input);
    view_set_enter_callback(v->view, mt_view_band_enter);
    view_set_exit_callback(v->view, mt_view_band_exit);
    return v;
}

void mt_view_band_free(MtViewBand* v) {
    furi_check(v);
    mt_view_band_exit(v);
    view_free(v->view);
    free(v);
}

View* mt_view_band_get_view(MtViewBand* v) {
    return v->view;
}
