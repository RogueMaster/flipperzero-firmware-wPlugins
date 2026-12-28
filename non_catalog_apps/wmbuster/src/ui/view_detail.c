/* Detail scene: render the selected meter on the DetailCanvas widget. */

#include "../app/wmbus_app_i.h"
#include "../protocol/wmbus_link.h"
#include "../protocol/wmbus_manuf.h"
#include "../protocol/wmbus_medium.h"
#include "../drivers/engine/driver.h"
#include "detail_canvas.h"
#include "status_rows.h"
#include "../app/meter_kinds.h"
#include "../app/meters_db.h"
#include <furi_hal_rtc.h>
#include <stdio.h>
#include <string.h>

static const char* skip_ws(const char* p) {
    while(*p == ' ' || *p == '\t')
        p++;
    return p;
}

static const char* take_word(const char* p, char* out, size_t cap) {
    p = skip_ws(p);
    size_t k = 0;
    while(*p && *p != ' ' && *p != '\t' && *p != '\n' && k < cap - 1)
        out[k++] = *p++;
    out[k] = 0;
    return p;
}

static const char* take_rest(const char* p, char* out, size_t cap) {
    p = skip_ws(p);
    size_t k = 0;
    while(*p && *p != '\n' && k < cap - 1)
        out[k++] = *p++;
    while(k > 0 && (out[k - 1] == ' ' || out[k - 1] == '\t'))
        k--;
    out[k] = 0;
    return p;
}

static bool keep_row(const char* label, const char* value) {
    if(!*value) return false;
    if((!strcmp(label, "Rad") || !strcmp(label, "Room")) && !strcmp(value, "0.00 C")) return false;
    return true;
}

/* Driver text is "Title\nLabel  Value\nLabel  Value\n..."
 * The first line is the title (the model on the Info page), so we
 * skip it and treat each subsequent line as one row. */
static size_t parse_rows(const char* text, DetailRow* rows, size_t cap) {
    if(!text || !*text) return 0;
    const char* nl = strchr(text, '\n');
    if(nl && *(nl + 1)) text = nl + 1;

    size_t n = 0;
    const char* p = text;
    while(*p && n < cap) {
        DetailRow row;
        p = take_word(p, row.label, sizeof(row.label));
        if(!*row.label) {
            if(*p == '\n') p++;
            continue;
        }
        p = take_rest(p, row.value, sizeof(row.value));
        if(*p == '\n') p++;
        if(keep_row(row.label, row.value)) rows[n++] = row;
    }
    return n;
}

/* Identity, pin state and RSSI sparkline for the Info page: the parts that
 * change with every packet, so the live refresh pushes only these. */
static void push_header(WmbusApp* app, const WmbusMeter* mt, bool pinned) {
    char m[4];
    wmbus_manuf_decode(mt->manuf, m);
    const char* model = wmbus_engine_model_name(mt->drv.manuf, mt->drv.version, mt->drv.medium);
    const char* med = wmbus_medium_str(meter_shown_medium(mt));

    char id_line[24];
    snprintf(id_line, sizeof(id_line), "%s %08lX", m, (unsigned long)mt->id);

    /* The routing bytes, so a screenshot is enough to find or write the
     * driver for a meter, including one no driver claims. */
    char type_line[24];
    snprintf(
        type_line, sizeof(type_line), "V=%02X T=%02X CI=%02X", mt->version, mt->medium, mt->ci);

    const char* badge = "";
    bool locked = mt->encrypted && !mt->decrypted_ok;
    if(mt->encrypted) {
        if(mt->decrypted_ok)
            badge = "DEC";
        else if(mt->have_key)
            badge = "BAD";
        else
            badge = "ENC";
    } else {
        switch(meter_lock(mt)) {
        case MeterLockClosed:
            badge = "+ENC";
            break;
        case MeterLockBad:
            badge = "+BAD";
            break;
        case MeterLockOpen:
            badge = "+DEC";
            break;
        default:
            break;
        }
    }
    detail_canvas_set_pinned(app->detail_canvas, pinned);
    detail_canvas_set_header(
        app->detail_canvas,
        id_line,
        model ? model : "",
        med ? med : "",
        type_line,
        mt->rssi,
        mt->telegram_count,
        badge,
        locked);

    /* A meter heard this session counts from its tick; one restored from
     * meters.csv only has the RTC time it was last heard. */
    uint32_t since = 0, interval = 0;
    meter_next_packet(mt, furi_get_tick(), &interval, &since);
    if(mt->restored) {
        uint32_t now = furi_hal_rtc_get_timestamp();
        since = (mt->last_rtc && now > mt->last_rtc) ? now - mt->last_rtc : 0;
    }
    detail_canvas_set_timing(app->detail_canvas, interval, since);

    int8_t hist[RSSI_HIST_LEN];
    size_t n = rssi_hist_copy(&mt->rssi_hist, hist, RSSI_HIST_LEN);
    detail_canvas_set_rssi_history(app->detail_canvas, hist, n);
}

static DetailRow* add_row(DetailRow* rows, size_t* n, const char* label) {
    DetailRow* r = &rows[(*n)++];
    snprintf(r->label, sizeof(r->label), "%s", label);
    r->value[0] = 0;
    return r;
}

/* The Encrypted page of a meter whose row shows its readings in clear.
 * `text` is the decrypted telegram, NULL while there is none or when it was
 * not kept (meters_db_enc_text_put). */
static void push_encrypted(WmbusApp* app, const WmbusMeter* mt, const char* text) {
    if(!meter_has_both(mt)) {
        detail_canvas_set_encrypted(app->detail_canvas, false, false, NULL, 0);
        return;
    }
    const MeterEncrypted* e = &mt->enc;
    DetailRow rows[DETAIL_ENC_ROWS];
    size_t n = 0;
    DetailRow* r;
    bool open = e->decrypted_ok && text;
    /* A reported problem is shown whether or not the telegram was
     * decrypted: the Data page has the status of the clear one. */
    if(e->has_status && e->status) n = status_rows(&e->drv, e->status, rows);
    if(open) {
        n += parse_rows(text, rows + n, DETAIL_ENC_ROWS - 3 - WMBUS_TPL_STATUS_PARTS);
    } else if(e->decrypted_ok) {
        r = add_row(rows, &n, "Readings");
        snprintf(r->value, sizeof(r->value), "no memory");
    } else {
        r = add_row(rows, &n, "Key");
        snprintf(r->value, sizeof(r->value), "%s", e->have_key ? "does not fit" : "none on file");
    }
    if(e->mode) {
        uint32_t s = (furi_get_tick() - mt->gaps[MeterKindEncrypted].last_ms) / 1000;
        r = add_row(rows, &n, "Heard");
        char ago[12];
        meter_duration_fmt(s, ago, sizeof(ago));
        snprintf(r->value, sizeof(r->value), "%s ago", ago);
        r = add_row(rows, &n, "Type");
        snprintf(
            r->value, sizeof(r->value), "V=%02X T=%02X CI=%02X", e->version, e->medium, e->ci);
        r = add_row(rows, &n, "Security");
        if(e->mode == WMBUS_ENC_ELL_CTR)
            snprintf(r->value, sizeof(r->value), "ELL CTR");
        else
            snprintf(r->value, sizeof(r->value), "mode %u", e->mode);
        if(!open && e->has_status && !e->status) n += status_rows(&e->drv, 0, rows + n);
    } else {
        r = add_row(rows, &n, "Heard");
        snprintf(r->value, sizeof(r->value), "not since start");
    }
    detail_canvas_set_encrypted(app->detail_canvas, true, !e->decrypted_ok, rows, n);
}

/* Decoded rows and the latest APDU for the Data page; OK there flips into
 * raw bytes for forensics or RE work. On entry (`live` false) the canvas
 * starts on the Info page in fields mode; a live update keeps the page,
 * scroll position and raw toggle. */
static void push_data(WmbusApp* app, const WmbusMeter* mt, bool live) {
    DetailRow rows[DETAIL_MAX_ROWS];
    size_t n = parse_rows(meter_text(mt), rows, DETAIL_MAX_ROWS - WMBUS_TPL_STATUS_PARTS);
    /* The TPL status byte: first when it reports a problem, so an alarm
     * or low battery shows without scrolling, else last under the
     * readings. */
    if(mt->has_status) {
        DetailRow st[WMBUS_TPL_STATUS_PARTS];
        size_t k = status_rows(&mt->drv, mt->status, st);
        size_t at = n;
        if(mt->status) {
            memmove(&rows[k], &rows[0], n * sizeof(rows[0]));
            at = 0;
        }
        memcpy(&rows[at], st, k * sizeof(st[0]));
        n += k;
    }
    if(live) {
        detail_canvas_update_data(app->detail_canvas, rows, n, meter_apdu(mt), mt->apdu_len);
    } else {
        detail_canvas_set_rows(app->detail_canvas, rows, n);
        detail_canvas_set_raw(app->detail_canvas, meter_apdu(mt), mt->apdu_len);
    }
    app->detail_shown_count = mt->telegram_count;
}

/* [< Scan] on the Info page: leave exactly as the Back key does. */
static void on_leave(void* ctx) {
    WmbusApp* app = ctx;
    scene_manager_handle_back_event(app->scene_manager);
}

/* [OK Pin] / [OK Unpin] on the Info page: toggle the shown meter's pin
 * and save favourites.csv. A full set (32 pins) leaves it unpinned. */
static void on_pin(void* ctx) {
    WmbusApp* app = ctx;
    WmbusFavourites copy;
    bool pinned = false, changed = false;
    if(furi_mutex_acquire(app->lock, 50) != FuriStatusOk) return;
    changed = wmbus_favourites_toggle(&app->favourites, app->detail_manuf, app->detail_id);
    pinned = wmbus_favourites_contains(&app->favourites, app->detail_manuf, app->detail_id);
    copy = app->favourites;
    furi_mutex_release(app->lock);
    /* SD write outside the lock, so the worker never waits on it. */
    if(changed) app->favourites_unsaved = !wmbus_favourites_save(app->storage, &copy);
    detail_canvas_set_pinned(app->detail_canvas, pinned);
}

/* Finder opened / closed on the Signal page: the worker beeps for this
 * meter only while it is open, and the backlight stays on so the dBm can
 * be read while walking around. */
static void set_finder(WmbusApp* app, bool on) {
    if(app->finder_active == on) return;
    app->finder_active = on;
    if(app->notifications)
        notification_message(
            app->notifications,
            on ? &sequence_display_backlight_enforce_on :
                 &sequence_display_backlight_enforce_auto);
}

/* [OK Key] on a locked meter's Data page: type its key. Back from there
 * re-enters this scene, which starts again on the Info page. */
static void on_key(void* ctx) {
    WmbusApp* app = ctx;
    scene_manager_next_scene(app->scene_manager, WmbusSceneKeyEntry);
}

static void on_finder(void* ctx, bool on) {
    set_finder(ctx, on);
}

/* The decrypted text beside the row, copied into `buf`; NULL when there is
 * none. Caller holds app->lock. */
static const char* copy_enc_text(WmbusApp* app, const WmbusMeter* mt, char* buf, size_t cap) {
    const char* s = meters_db_enc_text_get(app, mt->manuf, mt->id);
    if(!s) return NULL;
    snprintf(buf, cap, "%s", s);
    return buf;
}

void wmbus_view_detail_enter(void* ctx) {
    WmbusApp* app = ctx;
    wmbus_detail_view_open(app);
    detail_canvas_set_leave_callback(app->detail_canvas, on_leave, app);
    detail_canvas_set_pin_callback(app->detail_canvas, on_pin, app);
    detail_canvas_set_finder_callback(app->detail_canvas, on_finder, app);
    detail_canvas_set_key_callback(app->detail_canvas, on_key, app);

    WmbusMeterCopy copy; /* used after the lock is released */
    const WmbusMeter* mt = &copy.m;
    char enc_buf[WMBUS_TEXT_MAX];
    const char* enc_text = NULL;
    bool valid = false, pinned = false;
    if(furi_mutex_acquire(app->lock, 50) == FuriStatusOk) {
        if(app->selected >= 0 && (size_t)app->selected < app->meters.count) {
            wmbus_meter_copy(&copy, app->meters.rows[app->selected]);
            enc_text = copy_enc_text(app, mt, enc_buf, sizeof(enc_buf));
            pinned = wmbus_favourites_contains(&app->favourites, mt->manuf, mt->id);
            valid = true;
        }
        furi_mutex_release(app->lock);
    }
    if(!valid) {
        detail_canvas_set_pinned(app->detail_canvas, false);
        detail_canvas_set_header(app->detail_canvas, "(no meter)", "", "", "", 0, 0, "", false);
        detail_canvas_set_rssi_history(app->detail_canvas, NULL, 0);
        detail_canvas_set_rows(app->detail_canvas, NULL, 0);
        detail_canvas_set_raw(app->detail_canvas, NULL, 0);
        detail_canvas_set_encrypted(app->detail_canvas, false, false, NULL, 0);
        view_dispatcher_switch_to_view(app->view_dispatcher, WmbusViewDetailCanvas);
        wmbus_rare_view_close(app);
        return;
    }

    push_header(app, mt, pinned);
    push_data(app, mt, false);
    push_encrypted(app, mt, enc_text);

    /* Live refresh from the GUI tick: by (M, ID), not by `selected`,
     * because LRU eviction can hand this row to another meter. */
    app->detail_manuf = mt->manuf;
    app->detail_id = mt->id;
    app->last_shown_seq = app->telegram_seq;
    app->on_detail_view = true;

    view_dispatcher_switch_to_view(app->view_dispatcher, WmbusViewDetailCanvas);
    wmbus_rare_view_close(app); /* back from the key entry */
}

/* Called from every GUI tick while the detail screen is open. Updates the
 * identity, timing and sparkline, and the Data page rows and APDU when this meter
 * sent a new packet (the tick also fires for other meters); the page,
 * scroll position and raw toggle stay where the user left them.
 * If the meter was evicted the screen keeps its last frame. */
void wmbus_view_detail_refresh(WmbusApp* app) {
    if(!app->on_detail_view) return;

    WmbusMeterCopy copy; /* used after the lock is released */
    const WmbusMeter* mt = &copy.m;
    char enc_buf[WMBUS_TEXT_MAX];
    const char* enc_text = NULL;
    bool found = false, pinned = false;
    if(furi_mutex_acquire(app->lock, 50) == FuriStatusOk) {
        pinned = wmbus_favourites_contains(&app->favourites, app->detail_manuf, app->detail_id);
        const WmbusMeter* row = meter_table_find(&app->meters, app->detail_manuf, app->detail_id);
        if(row) {
            wmbus_meter_copy(&copy, row);
            enc_text = copy_enc_text(app, mt, enc_buf, sizeof(enc_buf));
            found = true;
        }
        furi_mutex_release(app->lock);
    }
    if(!found) return;
    push_header(app, mt, pinned);
    push_encrypted(app, mt, enc_text);
    if(mt->telegram_count != app->detail_shown_count) push_data(app, mt, true);
}

bool wmbus_view_detail_event(void* ctx, SceneManagerEvent ev) {
    UNUSED(ctx);
    UNUSED(ev);
    return false;
}

void wmbus_view_detail_exit(void* ctx) {
    WmbusApp* app = ctx;
    set_finder(app, false);
    app->on_detail_view = false;
}
