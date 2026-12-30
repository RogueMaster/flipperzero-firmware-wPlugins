/*
 * Custom canvas detail view for one meter, in three pages: Info (identity,
 * dBm, packet count; live), Data (label-aligned decoded values or a hex
 * dump of the APDU, scrolled with Up/Down; live) and Signal (RSSI sparkline with
 * min/max; live), plus the full-screen finder opened from Signal and, for
 * a meter that also sends encrypted, an Encrypted page after Data.
 * Left/Right step through the pages, Left on the Info page fires the leave
 * callback (back to the meter list), OK on the Info page fires the pin
 * callback, OK toggles raw on the Data page (on a locked meter OK fires the
 * key callback and a long OK toggles raw), OK on the Signal page opens
 * the finder and OK or Back closes it.
 *
 * Public API mirrors the philosophy of scan_canvas: caller pushes a
 * snapshot of the data via _set_*, the widget owns its own model and
 * input handling, and Back is routed through the standard navigation
 * callback that the scene manager provides.
 */

#pragma once

#include <gui/view.h>
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#include "detail_row.h"
#include "../app/water_history.h"

typedef struct DetailCanvas DetailCanvas;

DetailCanvas* detail_canvas_alloc(void);
void detail_canvas_free(DetailCanvas* dc);
View* detail_canvas_get_view(DetailCanvas* dc);
/* Heap that detail_canvas_alloc takes; the model comes on top. */
size_t detail_canvas_heap(void);

/* Lends the screen its model, detail_canvas_model_size bytes, which this
 * clears; NULL takes it back. Without one the screen is empty and ignores what
 * it is given. */
size_t detail_canvas_model_size(void);
void detail_canvas_set_model(DetailCanvas* dc, void* model);

/* Called when Left is pressed on the Info page, the [< Scan] button. The
 * caller leaves the screen the same way Back does. */
typedef void (*DetailCanvasLeaveCb)(void* ctx);
void detail_canvas_set_leave_callback(DetailCanvas* dc, DetailCanvasLeaveCb cb, void* ctx);

/* Called when OK is pressed on the Info page, the [OK Pin] / [OK Unpin]
 * button (shown once the meter has a packet). The caller toggles the pin
 * and pushes the new state with detail_canvas_set_pinned. */
typedef void (*DetailCanvasPinCb)(void* ctx);
void detail_canvas_set_pin_callback(DetailCanvas* dc, DetailCanvasPinCb cb, void* ctx);

/* Called when OK is pressed on the Data page of a locked meter, the
 * [OK Key] button. The caller opens key entry for the meter shown. */
typedef void (*DetailCanvasKeyCb)(void* ctx);
void detail_canvas_set_key_callback(DetailCanvas* dc, DetailCanvasKeyCb cb, void* ctx);

/* Called with on = true when OK on the Signal page opens the finder, and
 * with on = false when OK or Back closes it or a _set_rows / _set_raw
 * call resets the page. The finder is a big live dBm with its change from
 * the previous packet and a tall sparkline; the caller adds the sound. */
typedef void (*DetailCanvasFinderCb)(void* ctx, bool on);
void detail_canvas_set_finder_callback(DetailCanvas* dc, DetailCanvasFinderCb cb, void* ctx);

/* The History page, between Data (or Encrypted) and Signal: a bar for each of the
 * last WATER_HISTORY_DAYS days, Up/Down pick one. `present` false takes the page
 * away. Pushed live; keeps the rest. */
void detail_canvas_set_history_page(DetailCanvas* dc, bool present);
/* What it shows: the readings, or `text` (static) when that is not NULL. Selects
 * the newest day. */
void detail_canvas_set_history(DetailCanvas* dc, const WaterHistory* h, const char* text);
/* Called each time the page is entered, with "Reading..." on it: the caller reads
 * the card and calls detail_canvas_set_history. */
typedef void (*DetailCanvasHistoryCb)(void* ctx);
void detail_canvas_set_history_callback(DetailCanvas* dc, DetailCanvasHistoryCb cb, void* ctx);

/* Whether the meter shown is pinned: a pin mark in the title bar and the
 * Info page's centre button. Does not change the page, scroll position or
 * raw toggle, so it can be pushed live. */
void detail_canvas_set_pinned(DetailCanvas* dc, bool pinned);

/* What the decoded telegram says about the meter, for the Info page. `model`
 * may be empty when no driver claims it: the page then leads with the medium.
 * `type_line` holds the routing bytes, e.g. "V=94 T=72 CI=A2". Can be pushed
 * live, as the header. */
void detail_canvas_set_identity(
    DetailCanvas* dc,
    const char* model, /* e.g. "Techem FHKV-4" */
    const char* type_line);

/* Meter identity, shown on the Info page and (id + packets) in the Data
 * page's title bar. The `badge` string is drawn at the right
 * of the title bar: "ENC" / "DEC" / "BAD", with a "+" when
 * the readings come in clear and this is the second telegram, or "". `locked` (encrypted and
 * not decrypted) turns the Data page's OK into [OK Key]. Does not change the page,
 * scroll position or raw toggle, so it can be pushed live. */
void detail_canvas_set_header(
    DetailCanvas* dc,
    const char* id_line, /* e.g. "TCH 03776014"   */
    const char* medium, /* e.g. "Heat cost alloc."*/
    int8_t rssi,
    uint32_t telegram_count,
    const char* badge,
    bool locked);

/* Transmit timing: the learned interval in seconds (0 = unknown) and the
 * seconds since the last packet it is counted from (meter_next_packet). The Info page shows the interval,
 * or "late ..." when the meter is overdue; the finder counts down to the
 * next packet. Pushed live; changes nothing else. */
void detail_canvas_set_timing(DetailCanvas* dc, uint32_t interval_s, uint32_t since_s);

/* RSSI history for the Signal page sparkline, oldest first. Only the newest
 * RSSI_HIST_LEN samples are kept; fewer than two draw no sparkline. The
 * buffer is copied. Unlike _set_rows / _set_raw this does not reset the
 * page, scroll position or raw toggle, so it can be pushed live. */
void detail_canvas_set_rssi_history(DetailCanvas* dc, const int8_t* rssi, size_t n);

/* The Data page: a year and a half of monthly values and the five TPL status
 * flags beside the current ones. */
#define DETAIL_MAX_ROWS 32
/* The longest raw view. */
#define DETAIL_RAW_MAX  256

/* Label/value rows for the Data page. The caller filters out empty and
 * uninformative entries (see keep_row in view_detail.c). Resets the view
 * to the Info page in fields mode. */
void detail_canvas_set_rows(DetailCanvas* dc, const DetailRow* rows, size_t n);

/* Replace the Data page rows and the APDU of the meter already shown, for
 * live updates. Unlike _set_rows / _set_raw this keeps the page, the raw
 * toggle and an open finder; scroll positions are clamped to the new
 * length, and raw mode is left when the new APDU is empty. Both buffers
 * are copied. */
void detail_canvas_update_data(
    DetailCanvas* dc,
    const DetailRow* rows,
    size_t n,
    const uint8_t* apdu,
    size_t apdu_len);

/* Push the raw APDU bytes so the user can toggle the Data page into a
 * hex dump with OK. When `apdu` is NULL or `apdu_len` is zero the canvas
 * hides the toggle and stays in label/value mode. Resets the view to the
 * Info page. The buffer is copied;
 * the caller may free or reuse it after the call returns. */
void detail_canvas_set_raw(DetailCanvas* dc, const uint8_t* apdu, size_t apdu_len);

/* The Encrypted page, between Data and Signal: for a meter that sends its
 * readings in clear and also an encrypted telegram. `present` false takes
 * the page away; `locked` gives it the [OK Key] button. Up to
 * DETAIL_ENC_ROWS rows are copied. Pushed live; keeps the scroll. */
#define DETAIL_ENC_ROWS 24
void detail_canvas_set_encrypted(
    DetailCanvas* dc,
    bool present,
    bool locked,
    const DetailRow* rows,
    size_t n);
/* Replace the value of the row `label` there, if there is one: the time since
 * the packet, which goes on without one. */
void detail_canvas_set_encrypted_value(DetailCanvas* dc, const char* label, const char* value);
