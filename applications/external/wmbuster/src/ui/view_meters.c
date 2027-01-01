/* Meter list scene: sort and filter app->meters (meter_order.c) and
 * write the rows into ScanCanvas, all under the lock. The widget owns its own
 * cursor/scroll state; we re-render row contents in place. */

#include "../app/wmbus_app_i.h"
#include "../app/logger.h"
#include "../app/meter_order.h"
#include "../app/meter_type.h"
#include "../protocol/wmbus_manuf.h"
#include "../protocol/wmbus_medium.h"
#include "../radio/wmbus_worker.h"
#include "scan_canvas.h"
#include "../app/meter_kinds.h"
#include <furi_hal_light.h>
#include <furi_hal_resources.h>
#include <stdio.h>
#include <string.h>

/* ---- Row text ----
 *
 * "Heat 4721": the type as a word of at most 4 letters (or the
 * manufacturer, see ScanRow) and the last four hex digits of the ID. They
 * are normally enough to tell the meters of one building apart; the detail
 * screen has the full ID. Empty for a type without a word here, such as
 * the 0x37 of Techem's encrypted telegrams. */
static const char* medium_short(uint8_t med) {
    switch(med) {
    case 0x02:
        return "El";
    case 0x03:
        return "Gas";
    /* 0x43 / 0xC3: Techem heat (see wmbus_medium.c). */
    case 0x04:
    case 0x0C:
    case 0x0D:
    case 0x43:
    case 0xC3:
        return "Heat";
    case 0x05:
        return "Stm";
    /* 0x62 / 0x72: Techem's warm / cold water (see wmbus_medium.c). */
    case 0x06:
    case 0x15:
    case 0x62:
        return "HotW";
    case 0x07:
    case 0x16:
    case 0x17:
    case 0x72:
        return "Wat";
    /* 0x80: Techem's FHKV (see wmbus_medium.c). */
    case 0x08:
    case 0x80:
        return "HCA";
    case 0x0A:
    case 0x0B:
        return "Cool";
    case 0x1A:
        return "Smk";
    case 0x1B:
        return "Room";
    case 0x1C:
        return "Gdet";
    case 0x28:
        return "Sewg";
    default:
        return "";
    }
}

/* ---- Header label ---- */

static const char* filter_label(WmbusFilter f) {
    switch(f) {
    case WmbusFilterTop10:
        return "Top10";
    case WmbusFilterTop5:
        return "Top5";
    case WmbusFilterTop3:
        return "Top3";
    case WmbusFilterMine:
        return "Mine";
    default:
        return "All";
    }
}

static const char* type_label(WmbusTypeFilter t) {
    switch(t) {
    case WmbusTypeWater:
        return "Water";
    case WmbusTypeHeat:
        return "Heat";
    case WmbusTypeHca:
        return "HCA";
    case WmbusTypeElectricity:
        return "Electr";
    case WmbusTypeGas:
        return "Gas";
    case WmbusTypeOther:
        return "Other";
    default:
        return "All";
    }
}

/* "868.95 T+C INT". A filter that hides meters takes the frequency's place
 * (the mode implies it), so a short list never looks like lost meters. With
 * both filters on there is no room for the radio: "Top10 Water T+C". */
static void format_band(WmbusApp* app, char* out, size_t cap) {
    const char* mn = "T1";
    switch(app->settings.mode) {
    case WmbusModeT1:
        mn = "T1";
        break;
    case WmbusModeC1:
        mn = "C1";
        break;
    case WmbusModeCT:
        mn = "T+C";
        break;
    case WmbusModeS1:
        mn = "S1";
        break;
    default:
        break;
    }
    const char* radio = wmbus_worker_is_external(app->worker) ? "EXT" : "INT";
    const WmbusFilter filter = app->settings.filter;
    const WmbusTypeFilter type = app->settings.type;
    if(filter != WmbusFilterAll && type != WmbusTypeAll) {
        snprintf(out, cap, "%s %s %s", filter_label(filter), type_label(type), mn);
        return;
    }
    if(filter != WmbusFilterAll || type != WmbusTypeAll) {
        snprintf(
            out,
            cap,
            "%s %s %s",
            filter != WmbusFilterAll ? filter_label(filter) : type_label(type),
            mn,
            radio);
        return;
    }
    unsigned f = (unsigned)(app->settings.freq_hz / 1000);
    snprintf(out, cap, "%u.%02u %s %s", f / 1000, (f / 10) % 100, mn, radio);
}

/* ---- Tap callback bridge ---- */

static void on_pick(void* ctx, uint16_t meter_idx) {
    WmbusApp* app = ctx;
    app->selected = (int)meter_idx;
    scene_manager_next_scene(app->scene_manager, WmbusSceneDetail);
}

/* ---- Repopulate the canvas ---- */

/* Runs with app->lock and the list's model lock held. */
static size_t fill_rows(ScanRow* rows, void* ctx) {
    WmbusApp* app = ctx;
    MeterOrderRow keys[WMBUS_MAX_METERS];
    uint16_t order[WMBUS_MAX_METERS];
    for(size_t i = 0; i < app->meters.count; i++) {
        const WmbusMeter* m = app->meters.rows[i];
        keys[i].rssi = m->rssi;
        keys[i].pinned = wmbus_favourites_contains(&app->favourites, m->manuf, m->id);
        keys[i].hidden = !meter_type_shows(app->settings.type, m);
        keys[i].id = m->id;
        keys[i].last_seen_tick = m->last_seen_tick;
        keys[i].telegram_count = m->telegram_count;
    }
    size_t n = meter_order_build(
        keys, app->meters.count, app->settings.filter, app->settings.sort, order);

    for(size_t i = 0; i < n; i++) {
        const WmbusMeter* m = app->meters.rows[order[i]];
        rows[i].meter_idx = order[i];
        rows[i].rssi = m->rssi;
        rows[i].lock = meter_lock(m);
        rows[i].pinned = keys[order[i]].pinned;
        rows[i].restored = m->restored;
        const char* type = app->settings.show_brand ? "" : medium_short(meter_shown_medium(m));
        if(type[0])
            snprintf(rows[i].name, sizeof(rows[i].name), "%s", type);
        else
            wmbus_manuf_decode(m->manuf, rows[i].name);
        snprintf(rows[i].id, sizeof(rows[i].id), "%04X", (unsigned)(m->id & 0xFFFFu));
        /* No reading here: the driver that knows it is loaded only for the
         * meter's page. */
        meter_count_fmt(m->enc_count, rows[i].encrypted);
        meter_count_fmt(m->telegram_count - m->enc_count, rows[i].clear);
    }
    return n;
}

static void rebuild(WmbusApp* app) {
    /* Short timeout — never block the GUI thread on the worker. */
    if(furi_mutex_acquire(app->lock, 25) != FuriStatusOk) return;
    scan_canvas_fill_rows(app->scan_canvas, fill_rows, app);
    size_t total = app->meters.count;
    furi_mutex_release(app->lock);

    WmbusFilter filter = app->settings.filter; /* GUI thread only */
    char band[20];
    format_band(app, band, sizeof(band));
    /* Meters were heard and the filters hide them all: say why the list is
     * empty. */
    const char* empty_text = "Listening...";
    if(total > 0) {
        if(app->settings.type != WmbusTypeAll)
            empty_text = "No matching meters";
        else if(filter == WmbusFilterMine)
            empty_text = "No pinned meters";
    }
    scan_canvas_set_meta(app->scan_canvas, band, app->settings.show_brand, empty_text);
}

/* Between the footer buttons while the SD log is not written. */
void wmbus_view_meters_log_changed(WmbusApp* app) {
    app->shown_log_problem = wmbus_log_problem();
    scan_canvas_set_note(app->scan_canvas, app->shown_log_problem);
}

/* ---- Footer buttons ---- */

static void on_button(void* ctx, ScanButton button) {
    WmbusApp* app = ctx;
    if(button == ScanButtonConfig) {
        scene_manager_next_scene(app->scene_manager, WmbusSceneSettings);
        return;
    }
    app->settings.show_brand = !app->settings.show_brand;
    app->settings_unsaved = !wmbus_settings_save(app->storage, &app->settings);
    rebuild(app);
}

/* ---- Scene plumbing ---- */

void wmbus_view_meters_enter(void* ctx) {
    WmbusApp* app = ctx;
    /* The radio first, as it picks the one the header names. */
    if(!wmbus_scan_view_open(app) || !wmbus_scanning_start(app)) {
        wmbus_no_memory_show(app);
        wmbus_rare_view_close(app);
        return;
    }
    scan_canvas_set_tap_callback(app->scan_canvas, on_pick, app);
    scan_canvas_set_button_callback(app->scan_canvas, on_button, app);
    wmbus_view_meters_log_changed(app);
    rebuild(app);
    view_dispatcher_switch_to_view(app->view_dispatcher, WmbusViewScan);
    wmbus_rare_view_close(app); /* back from Config */
    app->on_meters_view = true;
    app->last_shown_seq = app->telegram_seq;
}

void wmbus_view_meters_refresh(WmbusApp* app) {
    if(!app->on_meters_view) return;
    rebuild(app);
}

bool wmbus_view_meters_event(void* ctx, SceneManagerEvent ev) {
    return wmbus_no_memory_event(ctx, ev);
}

void wmbus_view_meters_exit(void* ctx) {
    WmbusApp* app = ctx;
    app->on_meters_view = false;
    wmbus_no_memory_hide(app);
    /* Worker keeps running across navigation; the LED and the
     * per-telegram alert are gated by led_active / alerts_active in
     * wmbus_app.c. */
}
