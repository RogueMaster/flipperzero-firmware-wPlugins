/* Detail scene: render the selected meter on the DetailCanvas widget. The
 * driver pack for it is in memory only while this scene is open: we decode the
 * telegrams kept in the meter's row when it opens and with each new packet. */

#include "../app/wmbus_app_i.h"
#include "../protocol/wmbus_manuf.h"
#include "../protocol/wmbus_medium.h"
#include "../app/driver_packs.h"
#include "../app/meter_decode.h"
#include "detail_canvas.h"
#include "status_rows.h"
#include "../app/meter_kinds.h"
#include "../app/history_log.h"
#include "../app/water_history.h"
#include "../app/water_history_file.h"
#include <furi_hal_rtc.h>
#include <stdio.h>
#include <stdlib.h>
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
 * change with every packet or with time, so the live refresh pushes only
 * these. `mt` is a copy of the row without its telegrams. */
static void push_header(WmbusApp* app, const WmbusMeter* mt, bool pinned) {
    char m[4];
    wmbus_manuf_decode(mt->manuf, m);
    const char* med = wmbus_medium_str(meter_shown_medium(mt));

    char id_line[24];
    snprintf(id_line, sizeof(id_line), "%s %08lX", m, (unsigned long)mt->id);

    /* With a "+" when the readings come in clear and this is about the second
     * telegram. */
    static const char* const badges[] = {
        [MeterLockNone] = "+",
        [MeterLockClosed] = "+ENC",
        [MeterLockBad] = "+BAD",
        [MeterLockOpen] = "+DEC"};
    const MeterLock lock = meter_lock(mt);
    const bool only_enc = lock != MeterLockNone && !meter_has_clear(mt);
    const char* badge = badges[lock] + (only_enc || lock == MeterLockNone ? 1 : 0);
    detail_canvas_set_pinned(app->detail_canvas, pinned);
    detail_canvas_set_history_page(app->detail_canvas, history_log_has_page(app, mt, pinned));
    detail_canvas_set_header(
        app->detail_canvas,
        id_line,
        med ? med : "",
        mt->rssi,
        mt->telegram_count,
        badge,
        only_enc && lock != MeterLockOpen);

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

static void row_text(DetailRow* r, const char* label, const char* value) {
    snprintf(r->label, sizeof(r->label), "%s", label);
    snprintf(r->value, sizeof(r->value), "%s", value);
}

/* Exists while the pages are filled. */
typedef struct {
    MeterDecode decode;
    DetailRow rows[DETAIL_MAX_ROWS];
} PageWork;

/* The make of the meter whose driver speaks for the telegrams of each kind,
 * when that is not the sender's (wmbus_telegram_other_pack); 0 = it is. */
static uint16_t s_inner_manuf[MeterKind_Count];

/* Decode the telegram of the page's meter with the pack it needs. Returns with
 * app->lock held; *row is NULL when the meter is not in the table any more. */
static MeterDecodeResult decode_page(
    WmbusApp* app,
    MeterKind kind,
    MeterDecode* d,
    WmbusMeter** row,
    DriverPackResult* pack) {
    for(;;) {
        uint16_t* inner = &s_inner_manuf[kind];
        *pack = driver_packs_open(*inner ? *inner : app->detail_manuf);
        furi_mutex_acquire(app->lock, FuriWaitForever);
        *row = meter_table_find(&app->meters, app->detail_manuf, app->detail_id);
        if(!*row) return MeterDecodeNoFrame;
        MeterDecodeResult r = meter_decode(app, *row, kind, driver_packs_api(), inner, d);
        if(r != MeterDecodeOtherPack) return r;
        furi_mutex_release(app->lock);
    }
}

/* The readings, or why there are none, then the bytes themselves. */
static size_t
    reading_rows(const MeterDecode* d, DriverPackResult pack, DetailRow* rows, size_t cap) {
    if(pack == DriverPackOk || d->tg.state != WmbusTelegramOpen)
        return parse_rows(d->text, rows, cap);
    size_t n = 0;
    row_text(
        &rows[n++], "", pack == DriverPackNoMemory ? "Driver: no memory" : "Driver: not on SD");
    for(size_t at = 0; at < d->tg.len && n < cap; at += 8, n++) {
        rows[n].label[0] = 0;
        for(size_t i = 0; i < 8 && at + i < d->tg.len; i++)
            snprintf(rows[n].value + 2 * i, 3, "%02X", d->tg.data[at + i]);
    }
    return n;
}

/* No telegram in the row: the file it came from had none, or the heap was
 * short when it was heard. */
static const char* no_frame_text(const WmbusMeter* mt, MeterKind kind) {
    return mt->gaps[kind].have_last ? "Not kept: no memory" : "Waiting for packet";
}

/* Decoded rows and the records of the latest telegram for the Data page; OK
 * there flips into raw bytes for forensics or RE work. On entry (`live` false)
 * the canvas starts on the Info page in fields mode; a live update keeps the
 * page, scroll position and raw toggle. */
static void push_data(WmbusApp* app, PageWork* w, MeterKind kind, bool live) {
    MeterDecode* d = &w->decode;
    WmbusMeter* mt;
    DriverPackResult pack;
    MeterDecodeResult r = decode_page(app, kind, d, &mt, &pack);
    if(!mt) { /* evicted: the screen keeps what it shows */
        furi_mutex_release(app->lock);
        return;
    }

    /* The routing bytes, so a screenshot is enough to find or write the
     * driver for a meter, including one no driver claims. */
    char type_line[24];
    size_t at =
        (size_t)snprintf(type_line, sizeof(type_line), "V=%02X T=%02X", mt->version, mt->medium);
    const WmbusDriverApi* drivers = driver_packs_api();
    const char* model = NULL;
    const uint8_t* raw = NULL;
    size_t n, raw_len = 0;
    if(r == MeterDecodeNoFrame) {
        if(drivers) model = drivers->model_name(mt->manuf, mt->version, mt->medium);
        row_text(w->rows, "", no_frame_text(mt, kind));
        n = 1;
    } else {
        snprintf(type_line + at, sizeof(type_line) - at, " CI=%02X", d->tg.ci);
        if(drivers) model = wmbus_telegram_model(&d->tg, drivers);
        n = reading_rows(d, pack, w->rows, DETAIL_MAX_ROWS - WMBUS_TPL_STATUS_PARTS);
        /* The TPL status byte: first when it reports a problem, so an alarm
         * or low battery shows without scrolling, else last under the
         * readings. */
        if(d->link.has_tpl_status) {
            DetailRow st[WMBUS_TPL_STATUS_PARTS];
            size_t k = status_rows(drivers, &d->tg.drv, &d->link, st);
            size_t pos = n;
            if(status_rows_problem(st)) {
                memmove(&w->rows[k], &w->rows[0], n * sizeof(w->rows[0]));
                pos = 0;
            }
            memcpy(&w->rows[pos], st, k * sizeof(st[0]));
            n += k;
        }
        raw = d->tg.data;
        raw_len = d->tg.len;
    }
    detail_canvas_set_identity(app->detail_canvas, model ? model : "", type_line);
    if(live) {
        detail_canvas_update_data(app->detail_canvas, w->rows, n, raw, raw_len);
    } else {
        detail_canvas_set_rows(app->detail_canvas, w->rows, n);
        detail_canvas_set_raw(app->detail_canvas, raw, raw_len);
    }
    app->detail_shown_count = mt->telegram_count;
    furi_mutex_release(app->lock);
}

static void heard_text(const WmbusMeter* mt, char* out, size_t cap) {
    const MeterGaps* g = &mt->gaps[MeterKindEncrypted];
    if(!g->have_last) {
        snprintf(out, cap, "not since start");
        return;
    }
    char ago[12];
    meter_duration_fmt((furi_get_tick() - g->last_ms) / 1000, ago, sizeof(ago));
    snprintf(out, cap, "%s ago", ago);
}

/* The Encrypted page of a meter that also sends in clear. */
static void push_encrypted(WmbusApp* app, PageWork* w) {
    MeterDecode* d = &w->decode;
    DetailRow* rows = w->rows;
    WmbusMeter* mt;
    DriverPackResult pack;
    size_t n = 0;
    MeterDecodeResult res = decode_page(app, MeterKindEncrypted, d, &mt, &pack);
    if(!mt) {
        furi_mutex_release(app->lock);
        return;
    }
    char value[sizeof(rows->value)];
    if(res == MeterDecodeNoFrame) {
        row_text(&rows[n++], "", no_frame_text(mt, MeterKindEncrypted));
    } else {
        const WmbusDriverApi* drivers = driver_packs_api();
        const WmbusLinkFrame* link = &d->link;
        /* A reported problem is shown whether or not the telegram was
         * decrypted: the Data page has the status of the clear one. */
        if(link->has_tpl_status) {
            n = status_rows(drivers, &d->tg.drv, link, rows);
            if(!status_rows_problem(rows)) n = 0;
        }
        const bool ok = link->has_tpl_status && !n;
        if(d->tg.dec_ok)
            n += reading_rows(d, pack, rows + n, DETAIL_ENC_ROWS - 3 - WMBUS_TPL_STATUS_PARTS);
        else
            row_text(&rows[n++], "Key", d->tg.key_found ? "does not fit" : "none on file");
        heard_text(mt, value, sizeof(value));
        row_text(&rows[n++], "Heard", value);
        snprintf(
            value, sizeof(value), "V=%02X T=%02X CI=%02X", link->version, link->medium, d->tg.ci);
        row_text(&rows[n++], "Type", value);
        if(link->enc_mode == WMBUS_ENC_ELL_CTR)
            snprintf(value, sizeof(value), "ELL CTR");
        else
            snprintf(value, sizeof(value), "mode %u", link->enc_mode);
        row_text(&rows[n++], "Security", value);
        if(!d->tg.dec_ok && ok) n += status_rows(drivers, &d->tg.drv, link, rows + n);
    }
    detail_canvas_set_encrypted(
        app->detail_canvas, true, meter_lock(mt) != MeterLockOpen, rows, n);
    furi_mutex_release(app->lock);
}

/* A copy of the page's row without its telegrams. */
static bool copy_head(WmbusApp* app, WmbusMeter* out, bool* pinned) {
    bool found = false;
    if(furi_mutex_acquire(app->lock, 50) != FuriStatusOk) return false;
    const WmbusMeter* row = meter_table_find(&app->meters, app->detail_manuf, app->detail_id);
    if(row) {
        *out = *row;
        memset(out->frames, 0, sizeof(out->frames));
        found = true;
    }
    *pinned = wmbus_favourites_contains(&app->favourites, app->detail_manuf, app->detail_id);
    furi_mutex_release(app->lock);
    return found;
}

/* Fill the Data page and, for a meter with both kinds, the Encrypted one. */
static void push_pages(WmbusApp* app, const WmbusMeter* head, bool live) {
    /* The pack first: it is what needs the memory most. */
    const MeterKind kind = meter_has_clear(head) ? MeterKindClear : MeterKindEncrypted;
    driver_packs_open(s_inner_manuf[kind] ? s_inner_manuf[kind] : app->detail_manuf);
    if(!wmbus_heap_has(sizeof(PageWork))) {
        DetailRow row;
        row_text(&row, "", "Not enough memory");
        if(!live) detail_canvas_set_rows(app->detail_canvas, &row, 1);
        return;
    }
    PageWork* w = malloc(sizeof(*w));
    push_data(app, w, kind, live);
    if(meter_has_both(head))
        push_encrypted(app, w);
    else
        detail_canvas_set_encrypted(app->detail_canvas, false, false, NULL, 0);
    free(w);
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
    if(changed) {
        app->favourites_unsaved = !wmbus_favourites_save(app->storage, &copy);
        history_log_reset(app);
    }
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

/* The telegrams on the card become the readings of the History page here. */
typedef struct {
    WmbusApp* app;
    WaterHistory history;
    WaterHistoryFile file;
    WmbusLinkFrame link;
    WmbusTelegram tg;
    uint16_t inner_manuf; /* as s_inner_manuf */
    bool recent; /* there are some of the last 30 days */
    bool locked; /* some stayed encrypted */
    char text[WMBUS_TEXT_MAX];
} HistoryWork;

static bool history_want(void* ctx, uint32_t ts) {
    HistoryWork* w = ctx;
    return water_history_needs(&w->history, WATER_HISTORY_DAY(ts));
}

static void history_telegram(void* ctx, uint32_t ts, const uint8_t* frame, size_t len) {
    HistoryWork* w = ctx;
    const WmbusDriverApi* drivers = driver_packs_api();
    uint32_t litres;
    w->recent = true;
    if(!wmbus_link_parse(frame, len, &w->link)) return;
    /* Per telegram, so that the worker gets its turn between them. */
    furi_mutex_acquire(w->app->lock, FuriWaitForever);
    wmbus_app_open_telegram(w->app, &w->link, &w->tg);
    if(w->inner_manuf) wmbus_telegram_try_inner(&w->tg, drivers);
    if(w->tg.state == WmbusTelegramLocked) w->locked = true;
    const bool ok =
        wmbus_telegram_litres(&w->link, &w->tg, drivers, w->text, sizeof(w->text), &litres);
    furi_mutex_release(w->app->lock);
    if(ok) water_history_put(&w->history, WATER_HISTORY_DAY(ts), litres);
}

/* The History page was entered. */
static void on_history(void* ctx) {
    WmbusApp* app = ctx;
    const uint16_t today = WATER_HISTORY_DAY(furi_hal_rtc_get_timestamp());
    const char* text = NULL;
    WmbusMeter head;
    bool pinned;
    if(!copy_head(app, &head, &pinned)) {
        detail_canvas_set_history(app->detail_canvas, NULL, "Not in the list");
        return;
    }
    const uint16_t inner =
        s_inner_manuf[meter_has_clear(&head) ? MeterKindClear : MeterKindEncrypted];
    const DriverPackResult pack = driver_packs_open(inner ? inner : app->detail_manuf);
    HistoryWork* w = NULL;
    if(today < WATER_HISTORY_FIRST_DAY) {
        text = "Set the clock";
    } else if(pack == DriverPackMissing) {
        text = "Driver: not on SD";
    } else if(pack != DriverPackOk || !wmbus_heap_has(sizeof(*w) + WMBUS_OPEN_FILE_HEAP)) {
        text = "Not enough memory";
    } else {
        w = malloc(sizeof(*w));
        w->app = app;
        w->inner_manuf = inner;
        w->recent = w->locked = false;
        water_history_init(&w->history, today);
        water_history_file_init(
            &w->file, WMBUS_APP_HISTORY_DIR, app->detail_manuf, app->detail_id);
        const WaterHistorySink sink = {history_want, history_telegram, w};
        const bool any = water_history_file_read(&w->file, app->storage, &sink);
        if(!any)
            text = "Nothing recorded yet";
        else if(!w->recent)
            text = "Nothing for 30 days";
        else if(!w->history.have)
            text = w->locked ? "Needs the key" : "No water reading";
        else if(!water_history_step(&w->history, 0, true))
            text = "Needs a second day";
    }
    detail_canvas_set_history(app->detail_canvas, w ? &w->history : NULL, text);
    free(w);
}

static void on_finder(void* ctx, bool on) {
    set_finder(ctx, on);
}

void wmbus_view_detail_enter(void* ctx) {
    WmbusApp* app = ctx;
    wmbus_detail_view_open(app);
    detail_canvas_set_leave_callback(app->detail_canvas, on_leave, app);
    detail_canvas_set_pin_callback(app->detail_canvas, on_pin, app);
    detail_canvas_set_finder_callback(app->detail_canvas, on_finder, app);
    detail_canvas_set_key_callback(app->detail_canvas, on_key, app);
    detail_canvas_set_history_callback(app->detail_canvas, on_history, app);

    /* From here on by (M, ID), not by `selected`, because LRU eviction can hand
     * this row to another meter. */
    WmbusMeter head;
    bool valid = false, pinned = false;
    furi_mutex_acquire(app->lock, FuriWaitForever);
    if(app->selected >= 0 && (size_t)app->selected < app->meters.count) {
        const WmbusMeter* row = app->meters.rows[app->selected];
        app->detail_manuf = row->manuf;
        app->detail_id = row->id;
        valid = true;
    }
    furi_mutex_release(app->lock);
    if(valid) valid = copy_head(app, &head, &pinned);
    if(!valid) {
        detail_canvas_set_pinned(app->detail_canvas, false);
        detail_canvas_set_identity(app->detail_canvas, "", "");
        detail_canvas_set_header(app->detail_canvas, "(no meter)", "", 0, 0, "", false);
        detail_canvas_set_rssi_history(app->detail_canvas, NULL, 0);
        detail_canvas_set_rows(app->detail_canvas, NULL, 0);
        detail_canvas_set_raw(app->detail_canvas, NULL, 0);
        detail_canvas_set_encrypted(app->detail_canvas, false, false, NULL, 0);
        detail_canvas_set_history_page(app->detail_canvas, false);
        view_dispatcher_switch_to_view(app->view_dispatcher, WmbusViewDetailCanvas);
        wmbus_rare_view_close(app);
        return;
    }

    memset(s_inner_manuf, 0, sizeof(s_inner_manuf));
    push_pages(app, &head, false);
    /* Again, as a key that was just typed may have opened the telegram. */
    copy_head(app, &head, &pinned);
    push_header(app, &head, pinned);
    app->last_shown_seq = app->telegram_seq;
    app->on_detail_view = true;

    view_dispatcher_switch_to_view(app->view_dispatcher, WmbusViewDetailCanvas);
    wmbus_rare_view_close(app); /* back from the key entry */
}

/* Called from every GUI tick while the detail screen is open. Updates the
 * identity, timing and sparkline, and the pages when this meter
 * sent a new packet (the tick also fires for other meters); the page,
 * scroll position and raw toggle stay where the user left them.
 * If the meter was evicted the screen keeps its last frame. */
void wmbus_view_detail_refresh(WmbusApp* app) {
    if(!app->on_detail_view) return;

    WmbusMeter head;
    bool pinned = false;
    if(!copy_head(app, &head, &pinned)) return;
    if(head.telegram_count != app->detail_shown_count) {
        push_pages(app, &head, true);
        if(!copy_head(app, &head, &pinned)) return;
    }
    push_header(app, &head, pinned);
    char heard[sizeof(((DetailRow*)0)->value)];
    heard_text(&head, heard, sizeof(heard));
    detail_canvas_set_encrypted_value(app->detail_canvas, "Heard", heard);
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
    driver_packs_close();
}
