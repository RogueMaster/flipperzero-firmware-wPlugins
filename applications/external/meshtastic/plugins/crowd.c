// SPDX-License-Identifier: GPL-3.0-only
// Crowd gauge, a plugin: how many different nodes were heard today, counted in the node
// store on the SD card (so past the few dozen the app keeps in memory), and a graph of the
// day by quarter hour: the event filling up and emptying.
#include "../src/mt_icons.h"
#include "../src/mt_plugin.h"
#include "../src/mt_view_header.h"

#include <datetime/datetime.h>
#include <furi_hal_rtc.h>

typedef struct {
    const MtPluginHost* host;
    View* view;
    bool counted;
} MtCrowd;

typedef struct {
    bool counted;
    uint16_t today; // different nodes heard today
    uint16_t known; // in the store at all
    uint16_t day; // the Flipper's local day
    uint16_t bins[MT_STORE_BINS]; // nodes heard in each quarter hour
    uint16_t peak;
    uint8_t peak_bin;
} MtCrowdModel;

typedef struct {
    MtCrowdModel* count;
} MtCrowdScan;

static void mt_crowd_record(void* context, const MtStoreRecord* r) {
    MtCrowdModel* c = ((MtCrowdScan*)context)->count;
    c->known++;
    if(r->day != c->day) return;
    bool any = false;
    for(uint8_t b = 0; b < MT_STORE_BINS; b++) {
        if(r->bins[b / 8] & (1 << (b % 8))) {
            c->bins[b]++;
            any = true;
        }
    }
    if(any) c->today++;
}

static void mt_crowd_count(MtCrowd* c) {
    MtCrowdModel* count = malloc(sizeof(MtCrowdModel));
    memset(count, 0, sizeof(*count));
    count->day = (uint16_t)(furi_hal_rtc_get_timestamp() / 86400);
    MtCrowdScan scan = {count};
    c->host->store_scan(c->host->app, mt_crowd_record, &scan);
    for(uint8_t b = 0; b < MT_STORE_BINS; b++) {
        if(count->bins[b] > count->peak) {
            count->peak = count->bins[b];
            count->peak_bin = b;
        }
    }
    count->counted = true;
    with_view_model(c->view, MtCrowdModel * vm, { *vm = *count; }, true);
    free(count);
}

static void mt_crowd_draw(Canvas* canvas, void* _model) {
    MtCrowdModel* vm = _model;
    char line[32];
    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);
    if(!vm->counted) {
        mt_view_header_draw(canvas, "Crowd", NULL);
        canvas_draw_str(canvas, 0, 30, "Counting...");
        return;
    }
    snprintf(line, sizeof(line), "%u known", vm->known);
    mt_view_header_draw(canvas, "Crowd", line);
    canvas_set_font(canvas, FontBigNumbers);
    snprintf(line, sizeof(line), "%u", vm->today);
    canvas_draw_str(canvas, 0, 30, line);
    uint16_t w = canvas_string_width(canvas, line);
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str(canvas, w + 3, 22, "nodes");
    canvas_draw_str(canvas, w + 3, 30, "today");
    if(vm->peak) {
        snprintf(line, sizeof(line), "peak %u", vm->peak);
        canvas_draw_str_aligned(canvas, 127, 30, AlignRight, AlignBottom, line);
        snprintf(line, sizeof(line), "at %02u:%02u", vm->peak_bin / 4, (vm->peak_bin % 4) * 15);
        canvas_draw_str_aligned(canvas, 127, 22, AlignRight, AlignBottom, line);
    }
    // The day, a column a quarter hour, from midnight on the left; 6, 12 and 18 marked.
    const int32_t x0 = 16, base = 62, height = 26;
    uint16_t peak = vm->peak ? vm->peak : 1;
    for(uint8_t b = 0; b < MT_STORE_BINS; b++) {
        int32_t h = (int32_t)(vm->bins[b] * height / peak);
        if(vm->bins[b] && !h) h = 1;
        if(h) canvas_draw_line(canvas, x0 + b, base, x0 + b, base - h + 1);
    }
    for(uint8_t hour = 0; hour <= 24; hour += 6) {
        canvas_draw_dot(canvas, x0 + hour * 4, base + 1);
    }
    DateTime t;
    furi_hal_rtc_get_datetime(&t);
    int32_t now = x0 + t.hour * 4 + t.minute / 15;
    canvas_draw_line(canvas, now, base - height, now, base - height + 2); // now
    canvas_draw_str(canvas, 0, 62, "0h");
}

static void* mt_crowd_alloc(const MtPluginHost* host) {
    mt_icon_logo = host->logo;
    mt_icon_chirpy = host->chirpy;
    for(int part = 0; part < MtChirpyPartCount; part++) {
        mt_icon_chirpy_parts[part] = host->chirpy_parts[part];
    }
    MtCrowd* c = malloc(sizeof(MtCrowd));
    c->host = host;
    c->counted = false;
    c->view = view_alloc();
    view_allocate_model(c->view, ViewModelTypeLocking, sizeof(MtCrowdModel));
    with_view_model(c->view, MtCrowdModel * vm, { memset(vm, 0, sizeof(*vm)); }, false);
    view_set_draw_callback(c->view, mt_crowd_draw);
    return c;
}

static View* mt_crowd_view(void* context) {
    return ((MtCrowd*)context)->view;
}

static void mt_crowd_free(void* context) {
    MtCrowd* c = context;
    view_free(c->view);
    free(c);
}

// Counted once the screen is up (it waits on the card), and again each minute.
static void mt_crowd_tick(void* context) {
    MtCrowd* c = context;
    static uint32_t last;
    uint32_t now = furi_get_tick();
    if(!c->counted || now - last > furi_ms_to_ticks(60 * 1000)) {
        c->counted = true;
        last = now;
        mt_crowd_count(c);
    }
}

static const MtPluginApi mt_crowd_api = {
    .alloc = mt_crowd_alloc,
    .get_view = mt_crowd_view,
    .free = mt_crowd_free,
    .tick = mt_crowd_tick,
};

MT_PLUGIN_DEFINE(mt_plugin_crowd_ep, mt_crowd_api)
