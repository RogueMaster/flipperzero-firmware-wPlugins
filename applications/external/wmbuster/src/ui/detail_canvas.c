/* Detail canvas — one meter on three pages of the 128x64 monochrome canvas.
 *
 * Info page (live: follows every packet)
 *   y =  0..10   inverted title bar: pin mark when pinned, id left, badge
 *                ENC/DEC/BAD right
 *   y = 13..49   one field per line, FontSecondary, nothing shares a line
 *                with another field, so nothing has to be cut:
 *                model (omitted when no driver claims the meter), medium,
 *                "V=.. T=.. CI=..", latest dBm left + packet count right,
 *                with the transmit interval ("~4m") between them, or
 *                "late 2h" once the meter is silent for over 3 intervals
 *   y = 52..63   footer: [< Scan], [OK Pin] / [OK Unpin], [Data >]
 *
 * Data page (live: rows and APDU follow every packet, keeping the scroll
 *            position and the raw toggle)
 *   y =  0..10   inverted title bar: id left, packet count right
 *   y = 12..51   4 lines of 10 px: label in FontPrimary (bold) on the left,
 *                value in FontSecondary on the right. A label that does not
 *                fit beside its value is drawn in FontSecondary, and if that
 *                is too wide as well, the value goes to the next line
 *                (row_layout.h). Up/Down scroll by lines. A row
 *                with an empty label is a narrative line drawn full width.
 *                OK toggles a hex dump of the latest APDU, 8 bytes a row.
 *                On a locked meter (ENC / BAD) OK opens key entry
 *                through the key callback and a long OK toggles the dump.
 *   y = 52..63   footer: [< Info], [OK Key] when locked, else with an APDU
 *                [OK Raw] / [OK Fields], and [RSSI >]
 *
 * Encrypted page (live), only for a meter that sends in clear and also
 * encrypted: the state of the encrypted telegram or its decrypted values,
 * drawn like the Data page
 *   y = 52..63   footer: [< Data], [OK Key] until it is decrypted, [RSSI >]
 *
 * History page, only for a pinned water meter with History on (Config)
 *   y =  0..10   inverted title bar: id left, "30 days" right
 *   y = 14..36   a bar for each day up to yesterday, the average per day in
 *                height; one empty frame over days without a reading between
 *                them, dots where nothing is known or the reading fell
 *   y = 38..39   mark under the chosen day, Up is older, Down newer
 *   y = 42..51   its date and litres
 *   y = 52..63   footer: [< Data] or [< Encr], [RSSI >]
 *
 * Signal page (live)
 *   y =  0..10   inverted title bar: id left, latest dBm right
 *   y = 13..39   RSSI sparkline across the width, newest at the right
 *   y = 42..49   min and max dBm of the samples on screen
 *   y = 52..63   footer: [< Data], with a packet [OK Find]
 *
 * Finder (live, full screen, opened with OK on the Signal page)
 *   y =  0..10   inverted title bar: id left, packet count right
 *   y = 13..30   latest dBm in big digits; on the right the change from
 *                the previous packet ("+3" / "-2" / "=") and, once the
 *                interval is known, a countdown to the next packet
 *                ("next 1:20", "due", "late 0:40")
 *   y = 33..62   RSSI sparkline across the width, taller than on Signal
 *
 * Left/Right step through the pages that there are, Left on the Info page
 * leaves the screen through the leave callback (as Back does), OK on the
 * Info page fires the pin callback (pin / unpin the meter), Up/Down
 * scroll the Data page, OK on a locked meter's Data page fires the key
 * callback, OK on the Signal page opens the finder and OK or
 * Back closes it (both fire the finder callback), Back elsewhere leaves
 * via the standard navigation callback. */

#include "detail_canvas.h"
#include "../app/wmbus_app_i.h"
#include "../app/meter_interval.h"
#include "row_layout.h"

#include <gui/canvas.h>
#include <gui/elements.h>
#include <input/input.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#define TITLE_H                  11
#define FOOTER_TOP               52 /* elements_button_* are 12 px */
#define DETAIL_ROW_H             10
#define DETAIL_LIST_TOP          (TITLE_H + 1)
#define DETAIL_VISIBLE           ((FOOTER_TOP - DETAIL_LIST_TOP) / DETAIL_ROW_H)
#define DETAIL_RAW_BYTES_PER_ROW 8

/* Signal page sparkline: one 3-px bar per sample with a 1-px gap, as many
 * of the newest samples as the width holds (31 of RSSI_HIST_LEN). */
#define SPARK_TOP           13
#define SPARK_BASE_Y        39 /* bottom pixel row of the bars */
#define SPARK_H             (SPARK_BASE_Y - SPARK_TOP + 1)
#define FINDER_DBM_Y        30 /* baseline of the big dBm digits */
#define FINDER_DELTA_Y      21 /* baseline of the dBm change */
#define FINDER_SPARK_TOP    33
#define FINDER_SPARK_BASE_Y 62
#define FINDER_SPARK_H      (FINDER_SPARK_BASE_Y - FINDER_SPARK_TOP + 1)
/* History page: 30 bars like those of the sparkline. */
#define HIST_LEFT           5
#define HIST_BASE_Y         36
#define HIST_H              23
#define SPARK_BAR_W         3
#define SPARK_STEP          (SPARK_BAR_W + 1)
#define GAP                 4 /* px between side-by-side text */

/* PageFinder is entered with OK on PageSignal, never with Left/Right. */
enum {
    PageInfo = 0,
    PageData,
    PageEnc,
    PageHist,
    PageSignal,
    PageFinder
};

typedef struct {
    char id_line[24];
    char model[28];
    char medium[28];
    char type_line[24];
    int8_t rssi;
    uint32_t telegram_count;
    uint32_t interval_s; /* learned transmit interval, 0 = unknown */
    uint32_t since_s; /* seconds since the meter's last packet  */
    int8_t rssi_hist[RSSI_HIST_LEN]; /* oldest first */
    uint8_t rssi_hist_len;
    char badge[5]; /* "ENC", "DEC", "BAD" or empty           */
    bool pinned; /* favourite meter                        */
    bool locked; /* encrypted, not decrypted: OK is Key    */
    uint8_t page;
    DetailRow rows[DETAIL_MAX_ROWS];
    size_t row_count;
    size_t lines; /* on screen, as the last drawing found   */
    size_t scroll; /* in lines                               */
    bool has_enc; /* the Encrypted page exists              */
    bool enc_locked; /* not decrypted: OK is Key there         */
    DetailRow enc_rows[DETAIL_ENC_ROWS];
    size_t enc_count;
    size_t enc_lines;
    size_t enc_scroll;
    bool has_hist; /* the History page exists                */
    uint8_t hist_ago; /* the chosen day, 0 = none               */
    const char* hist_text; /* instead of the bars                    */
    WaterHistory hist;
    /* Raw mode: cached APDU + cursor for OK-toggled hex dump. */
    uint8_t apdu[DETAIL_RAW_MAX];
    size_t apdu_len;
    bool raw_view;
    size_t raw_scroll; /* row index into the dump grid             */
} DetailModel;

/* What the view holds: the model itself is lent by the caller, NULL while the
 * other screen has it. Code in with_model is skipped then. */
typedef struct {
    DetailModel* m;
} DetailModelRef;

#define with_model(dc, code, update) \
    with_view_model(                 \
        (dc)->view,                  \
        DetailModelRef* ref,         \
        {                            \
            DetailModel* m = ref->m; \
            if(m) code               \
        },                           \
        update)

struct DetailCanvas {
    View* view;
    DetailCanvasLeaveCb leave_cb;
    void* leave_ctx;
    DetailCanvasPinCb pin_cb;
    void* pin_ctx;
    DetailCanvasFinderCb finder_cb;
    void* finder_ctx;
    DetailCanvasKeyCb key_cb;
    void* key_ctx;
    DetailCanvasHistoryCb hist_cb;
    void* hist_ctx;
};

static bool has_page(const DetailModel* m, uint8_t page) {
    return (page != PageEnc || m->has_enc) && (page != PageHist || m->has_hist);
}

/* What the footer calls the page that Right or Left leads to. */
static const char* neighbour(const DetailModel* m, int step) {
    static const char* const name[] = {
        [PageInfo] = "Info",
        [PageData] = "Data",
        [PageEnc] = "Encr",
        [PageHist] = "Hist",
        [PageSignal] = "RSSI"};
    uint8_t page = m->page;
    do
        page = (uint8_t)(page + step);
    while(!has_page(m, page));
    return name[page];
}

/* ---------- Drawing ---------- */

/* Truncate `s` (in place) to at most `max_w` pixels in the current font,
 * appending a single-character ellipsis (".") when shortened. The Flipper
 * fonts don't include U+2026, hence the ASCII fallback. */
static void fit_with_ellipsis(Canvas* c, char* s, int max_w) {
    if(canvas_string_width(c, s) <= max_w) return;
    size_t n = strlen(s);
    while(n > 1) {
        s[n - 1] = '.';
        s[n] = 0;
        if(canvas_string_width(c, s) <= max_w) return;
        n--;
    }
}

/* Draw `src` at (x, y) in the current font, shortened to `max_w` px. */
static void draw_fit(Canvas* c, int x, int y, const char* src, int max_w) {
    char tmp[32];
    strncpy(tmp, src, sizeof(tmp) - 1);
    tmp[sizeof(tmp) - 1] = 0;
    fit_with_ellipsis(c, tmp, max_w);
    canvas_draw_str(c, x, y, tmp);
}

static void format_pkt(const DetailModel* m, char* out, size_t cap) {
    snprintf(out, cap, "%lu pkt", (unsigned long)m->telegram_count);
}

static void format_dbm(const DetailModel* m, char* out, size_t cap) {
    snprintf(out, cap, "%d dBm", (int)m->rssi);
}

/* Number of the newest samples that fit in `w` px of sparkline. */
static size_t spark_fit(const DetailModel* m, int w) {
    size_t n = m->rssi_hist_len;
    size_t fit = (size_t)((w + 1) / SPARK_STEP);
    return n > fit ? fit : n;
}

/* RSSI history as filled bars in x = [left, right), newest at the right
 * end, so the graph grows leftwards as packets arrive. Only the samples
 * that fit are scaled, so the height always uses what is on screen.
 * Before the second packet a dotted baseline marks the graph's place.
 * `base_y` is the bottom pixel row of the bars, `h` their full height. */
static void
    draw_sparkline(Canvas* c, const DetailModel* m, int left, int right, int base_y, uint8_t h) {
    size_t n = spark_fit(m, right - left);
    if(n < 2) {
        for(int x = left; x < right; x += 2)
            canvas_draw_dot(c, x, base_y);
        return;
    }
    const int8_t* v = m->rssi_hist + (m->rssi_hist_len - n);

    uint8_t y[RSSI_HIST_LEN];
    rssi_spark_scale(v, n, h, y);
    int x0 = right - (int)n * SPARK_STEP + 1;
    for(size_t i = 0; i < n; i++) {
        int x = x0 + (int)i * SPARK_STEP;
        canvas_draw_box(c, x, base_y - y[i], SPARK_BAR_W, y[i] + 1);
    }
}

/* Inverted title bar shared by the detail pages; `right` is drawn
 * right-aligned. Leaves FontSecondary set: elements_button_* draw in the
 * current font, and every footer must be regular. */
static void draw_title(Canvas* c, const char* id, bool pinned, const char* right) {
    canvas_set_color(c, ColorBlack);
    canvas_draw_box(c, 0, 0, 128, TITLE_H);
    canvas_set_color(c, ColorWhite);

    canvas_set_font(c, FontSecondary);
    int right_x = 128 - 2;
    if(right && right[0]) right_x -= (int)canvas_string_width(c, right);
    if(right && right[0]) canvas_draw_str(c, right_x, 9, right);

    int id_x = 2;
    if(pinned) {
        /* Pin mark, as in the meter list: 3x3 head on a 1-px stem. */
        canvas_draw_box(c, 2, 2, 3, 3);
        canvas_draw_line(c, 3, 5, 3, 7);
        id_x = 7;
    }
    draw_fit(c, id_x, 9, id, right_x - GAP - id_x);
    canvas_set_color(c, ColorBlack);
}

static void draw_info(Canvas* c, const DetailModel* m) {
    draw_title(c, m->id_line, m->pinned, m->badge);
    elements_button_left(c, "Scan");
    if(m->telegram_count) elements_button_center(c, m->pinned ? "Unpin" : "Pin");
    elements_button_right(c, "Data");
    canvas_set_font(c, FontSecondary);

    if(m->telegram_count == 0) {
        canvas_draw_str_aligned(c, 64, 32, AlignCenter, AlignCenter, "(no data yet)");
        return;
    }

    /* One field per line; a missing model or medium leaves no gap. */
    int y = 20;
    if(m->model[0]) {
        draw_fit(c, 2, y, m->model, 124);
        y += 9;
    }
    if(m->medium[0]) {
        draw_fit(c, 2, y, m->medium, 124);
        y += 9;
    }
    canvas_draw_str(c, 2, y, m->type_line);
    y += 9;

    char dbm[12], pkt[16];
    format_dbm(m, dbm, sizeof(dbm));
    format_pkt(m, pkt, sizeof(pkt));
    canvas_draw_str(c, 2, y, dbm);
    int pkt_x = 128 - 2 - (int)canvas_string_width(c, pkt);
    canvas_draw_str(c, pkt_x, y, pkt);

    /* Transmit interval between the two, or how long an overdue meter
     * has been silent. */
    char iv[20] = "";
    if(meter_overdue(m->interval_s, m->since_s)) {
        char d[12];
        meter_duration_fmt(m->since_s, d, sizeof(d));
        snprintf(iv, sizeof(iv), "late %s", d);
    } else {
        meter_interval_fmt(m->interval_s, iv, sizeof(iv));
    }
    if(iv[0]) {
        int left = 2 + (int)canvas_string_width(c, dbm) + GAP;
        int w = (int)canvas_string_width(c, iv);
        if(w <= pkt_x - GAP - left) {
            int x = 64 - w / 2;
            if(x < left) x = left;
            if(x + w > pkt_x - GAP) x = pkt_x - GAP - w;
            canvas_draw_str(c, x, y, iv);
        }
    }
}

/* Finder countdown to the meter's next packet: "next 1:20", "due" in the
 * few seconds around the expected time, then "late 0:40" past it. Empty
 * while the interval is unknown. */
static void format_next(const DetailModel* m, char* out, size_t cap) {
    out[0] = 0;
    if(!m->interval_s) return;
    uint32_t slack = meter_due_slack(m->interval_s);
    char t[12];
    if(m->since_s < m->interval_s) {
        meter_countdown_fmt(m->interval_s - m->since_s, t, sizeof(t));
        snprintf(out, cap, "next %s", t);
    } else if(m->since_s <= m->interval_s + slack) {
        snprintf(out, cap, "due");
    } else {
        meter_countdown_fmt(m->since_s - m->interval_s, t, sizeof(t));
        snprintf(out, cap, "late %s", t);
    }
}

static void draw_signal(Canvas* c, const DetailModel* m) {
    char dbm[12];
    format_dbm(m, dbm, sizeof(dbm));
    draw_title(c, m->id_line, m->pinned, m->telegram_count ? dbm : "");
    elements_button_left(c, neighbour(m, -1));
    if(m->telegram_count) elements_button_center(c, "Find");

    if(m->telegram_count == 0) {
        canvas_set_font(c, FontSecondary);
        canvas_draw_str_aligned(c, 64, 32, AlignCenter, AlignCenter, "(no data yet)");
        return;
    }

    draw_sparkline(c, m, 2, 126, SPARK_BASE_Y, SPARK_H);

    /* Range of the samples on screen: what the bar heights span. */
    size_t n = spark_fit(m, 124);
    if(n == 0) return;
    const int8_t* v = m->rssi_hist + (m->rssi_hist_len - n);
    int lo = v[0], hi = v[0];
    for(size_t i = 1; i < n; i++) {
        if(v[i] < lo) lo = v[i];
        if(v[i] > hi) hi = v[i];
    }
    char lo_s[16], hi_s[16];
    snprintf(lo_s, sizeof(lo_s), "min %d", lo);
    snprintf(hi_s, sizeof(hi_s), "max %d", hi);
    canvas_set_font(c, FontSecondary);
    canvas_draw_str(c, 2, 49, lo_s);
    canvas_draw_str(c, 128 - 2 - (int)canvas_string_width(c, hi_s), 49, hi_s);
}

/* Full-screen finder: the latest dBm large enough to read at arm's length,
 * whether it rose or fell since the previous packet, and a tall sparkline. */
static void draw_finder(Canvas* c, const DetailModel* m) {
    char pkt[16];
    format_pkt(m, pkt, sizeof(pkt));
    draw_title(c, m->id_line, m->pinned, pkt);

    /* FontBigNumbers may lack a '-' glyph: the sign is a drawn bar. */
    int rssi = m->rssi;
    int x = 2;
    if(rssi < 0) {
        canvas_draw_box(c, x, FINDER_DBM_Y - 8, 8, 3);
        x += 10;
    }
    char digits[8];
    snprintf(digits, sizeof(digits), "%d", rssi < 0 ? -rssi : rssi);
    canvas_set_font(c, FontBigNumbers);
    canvas_draw_str(c, x, FINDER_DBM_Y, digits);
    x += (int)canvas_string_width(c, digits) + 2;
    canvas_set_font(c, FontSecondary);
    canvas_draw_str(c, x, FINDER_DBM_Y, "dBm");

    if(m->rssi_hist_len >= 2) {
        int d = m->rssi_hist[m->rssi_hist_len - 1] - m->rssi_hist[m->rssi_hist_len - 2];
        char delta[8];
        if(d == 0)
            snprintf(delta, sizeof(delta), "=");
        else
            snprintf(delta, sizeof(delta), "%+d", d);
        canvas_set_font(c, FontPrimary);
        canvas_draw_str(c, 126 - (int)canvas_string_width(c, delta), FINDER_DELTA_Y, delta);
        canvas_set_font(c, FontSecondary);
    }

    char next[20];
    format_next(m, next, sizeof(next));
    if(next[0]) canvas_draw_str(c, 126 - (int)canvas_string_width(c, next), FINDER_DBM_Y, next);

    draw_sparkline(c, m, 2, 126, FINDER_SPARK_BASE_Y, FINDER_SPARK_H);
}

static size_t detail_scroll_positions(size_t row_count) {
    if(row_count <= DETAIL_VISIBLE) return 1;
    return row_count - DETAIL_VISIBLE + 1;
}

static size_t detail_scroll_max(size_t row_count) {
    return detail_scroll_positions(row_count) - 1;
}

static int row_baseline(size_t visible_idx) {
    return DETAIL_LIST_TOP + (int)visible_idx * DETAIL_ROW_H + DETAIL_ROW_H - 2;
}

static int row_width(void* ctx, bool bold, const char* s) {
    Canvas* c = ctx;
    canvas_set_font(c, bold ? FontPrimary : FontSecondary);
    return canvas_string_width(c, s);
}

/* The fonts' widths are known only here, so this is where the rows become
 * lines: `lines` is set for the keys, and `scroll` limited to them, as new rows
 * may take fewer. */
static void
    draw_rows(Canvas* c, const DetailRow* rows, size_t row_count, size_t* lines, size_t* scroll) {
    if(row_count == 0) {
        *lines = *scroll = 0;
        canvas_set_font(c, FontSecondary);
        canvas_draw_str_aligned(c, 64, 32, AlignCenter, AlignCenter, "(no data yet)");
        return;
    }

    /* The scrollbar takes 4 px, which may move a value to a line of its own. */
    int right_edge = 126;
    *lines = row_lines(rows, row_count, right_edge - 2, row_width, c);
    const bool has_scrollbar = *lines > DETAIL_VISIBLE;
    if(has_scrollbar) {
        right_edge = 122;
        *lines = row_lines(rows, row_count, right_edge - 2, row_width, c);
    }
    if(*scroll > detail_scroll_max(*lines)) *scroll = detail_scroll_max(*lines);

    const size_t end = *scroll + DETAIL_VISIBLE;
    size_t line = 0;
    for(size_t i = 0; i < row_count && line < end; i++, line++) {
        const DetailRow r = row_shown(&rows[i]);
        const RowStyle style = row_style(&r, right_edge - 2, row_width, c);

        if(style != RowNote && line >= *scroll) {
            canvas_set_font(c, style == RowThin ? FontSecondary : FontPrimary);
            canvas_draw_str(c, 2, row_baseline(line - *scroll), r.label);
        }
        if(style == RowSplit) line++;
        if(line < *scroll || line >= end) continue;

        const int y = row_baseline(line - *scroll);
        const int value_w = row_width(c, false, r.value);
        /* A note, or a text wider than the screen, starts at the left. */
        if(style == RowNote || value_w > right_edge - 2)
            draw_fit(c, 2, y, r.value, right_edge - 2);
        else
            canvas_draw_str(c, right_edge - value_w, y, r.value);
    }
    /* For the footer: the last line may be a bold label without its value. */
    canvas_set_font(c, FontSecondary);

    if(has_scrollbar) {
        elements_scrollbar_pos(
            c,
            127,
            DETAIL_LIST_TOP,
            FOOTER_TOP - DETAIL_LIST_TOP,
            *scroll,
            detail_scroll_positions(*lines));
    }
}

static size_t raw_rows(const DetailModel* m) {
    return (m->apdu_len + DETAIL_RAW_BYTES_PER_ROW - 1) / DETAIL_RAW_BYTES_PER_ROW;
}

/* Hex dump rendering — DETAIL_RAW_BYTES_PER_ROW bytes per row, the byte
 * offset in the leftmost column so a developer can correlate with a
 * decoder spec. */
static void draw_raw(Canvas* c, const DetailModel* m) {
    canvas_set_font(c, FontSecondary);

    size_t total_rows = raw_rows(m);
    size_t scroll_positions = detail_scroll_positions(total_rows);
    bool has_scrollbar = scroll_positions > 1;
    size_t end = m->raw_scroll + DETAIL_VISIBLE;
    if(end > total_rows) end = total_rows;

    for(size_t i = m->raw_scroll; i < end; i++) {
        int y = row_baseline(i - m->raw_scroll);
        size_t off = i * DETAIL_RAW_BYTES_PER_ROW;
        char line[40];
        int pos = snprintf(line, sizeof(line), "%02X ", (unsigned)off);
        for(size_t k = 0; k < DETAIL_RAW_BYTES_PER_ROW && off + k < m->apdu_len; k++) {
            pos += snprintf(line + pos, sizeof(line) - pos, "%02X", m->apdu[off + k]);
        }
        canvas_draw_str(c, 2, y, line);
    }

    if(has_scrollbar) {
        elements_scrollbar_pos(
            c, 127, DETAIL_LIST_TOP, FOOTER_TOP - DETAIL_LIST_TOP, m->raw_scroll, scroll_positions);
    }
}

static void draw_data(Canvas* c, DetailModel* m) {
    char pkt[16];
    format_pkt(m, pkt, sizeof(pkt));
    draw_title(c, m->id_line, m->pinned, m->telegram_count ? pkt : "");

    if(m->raw_view)
        draw_raw(c, m);
    else
        draw_rows(c, m->rows, m->row_count, &m->lines, &m->scroll);

    elements_button_left(c, "Info");
    if(m->locked)
        elements_button_center(c, "Key");
    else if(m->apdu_len > 0)
        elements_button_center(c, m->raw_view ? "Fields" : "Raw");
    elements_button_right(c, neighbour(m, 1));
}

static void draw_enc(Canvas* c, DetailModel* m) {
    draw_title(c, m->id_line, m->pinned, m->enc_locked ? "encrypted" : "decrypted");
    draw_rows(c, m->enc_rows, m->enc_count, &m->enc_lines, &m->enc_scroll);
    elements_button_left(c, "Data");
    if(m->enc_locked) elements_button_center(c, "Key");
    elements_button_right(c, neighbour(m, 1));
}

/* Left edge of the bar of the day `ago`; yesterday is at the right. */
static int hist_x(unsigned ago) {
    return HIST_LEFT + (int)(WATER_HISTORY_DAYS - ago) * SPARK_STEP;
}

static void draw_history(Canvas* c, const DetailModel* m) {
    draw_title(c, m->id_line, m->pinned, "30 days");
    elements_button_left(c, neighbour(m, -1));
    elements_button_right(c, neighbour(m, 1));
    if(m->hist_text) {
        canvas_draw_str_aligned(c, 64, 32, AlignCenter, AlignCenter, m->hist_text);
        return;
    }

    const WaterHistory* h = &m->hist;
    for(unsigned ago = WATER_HISTORY_DAYS; ago > 0; ago--) {
        const int x = hist_x(ago);
        WaterSpan s;
        if(!water_history_span(h, ago, &s) || s.fell) {
            canvas_draw_dot(c, x + 1, HIST_BASE_Y);
            continue;
        }
        const int px = (int)water_history_height(h, &s, HIST_H);
        const int w = hist_x(s.last) + SPARK_BAR_W - x;
        if(px == 0) /* no consumption: a line on the ground */
            canvas_draw_line(c, x, HIST_BASE_Y, x + w - 1, HIST_BASE_Y);
        else if(s.first == s.last || px < 3)
            canvas_draw_box(c, x, HIST_BASE_Y - px + 1, w, px);
        else
            canvas_draw_frame(c, x, HIST_BASE_Y - px + 1, w, px);
        ago = s.last;
    }

    WaterSpan s;
    if(!water_history_span(h, m->hist_ago, &s)) return;
    const int mid = (hist_x(s.first) + hist_x(s.last) + SPARK_BAR_W - 1) / 2;
    canvas_draw_dot(c, mid, HIST_BASE_Y + 2);
    canvas_draw_line(c, mid - 1, HIST_BASE_Y + 3, mid + 1, HIST_BASE_Y + 3);
    char dates[20], amount[16];
    water_history_dates(h, &s, dates, sizeof(dates));
    water_history_amount(&s, amount, sizeof(amount));
    canvas_draw_str(c, 2, 50, dates);
    canvas_set_font(c, s.fell ? FontSecondary : FontPrimary);
    canvas_draw_str(c, 126 - (int)canvas_string_width(c, amount), 50, amount);
}

static void detail_view_draw(Canvas* c, void* m_) {
    DetailModel* m = ((const DetailModelRef*)m_)->m;
    canvas_clear(c);
    if(!m) return;
    if(m->page == PageData)
        draw_data(c, m);
    else if(m->page == PageEnc)
        draw_enc(c, m);
    else if(m->page == PageHist)
        draw_history(c, m);
    else if(m->page == PageSignal)
        draw_signal(c, m);
    else if(m->page == PageFinder)
        draw_finder(c, m);
    else
        draw_info(c, m);
}

/* Move a scroll cursor one step for Up/Down; true when it changed. */
static bool step_scroll(size_t* scroll, size_t total_rows, InputKey key) {
    size_t max_scroll = detail_scroll_max(total_rows);
    if(key == InputKeyUp && *scroll > 0) {
        (*scroll)--;
        return true;
    }
    if(key == InputKeyDown && *scroll < max_scroll) {
        (*scroll)++;
        return true;
    }
    return false;
}

static bool detail_view_input(InputEvent* ev, void* ctx) {
    DetailCanvas* dc = ctx;
    /* Long presses only for OK: a long OK on a locked meter's Data page is
     * the raw toggle, since its short OK opens key entry. */
    if(ev->type == InputTypeLong) {
        if(ev->key != InputKeyOk) return false;
    } else if(ev->type != InputTypeShort && ev->type != InputTypeRepeat) {
        return false;
    }
    bool leave = false;
    bool pin = false;
    bool key = false;
    bool need = false;
    bool finder_on = false, finder_off = false;
    bool history = false;
    bool consumed = true;
    with_model(
        dc,
        {
            const uint8_t page = m->page;
            if(m->page == PageFinder) {
                /* OK or Back close the finder; every other key is ignored. */
                if((ev->key == InputKeyOk || ev->key == InputKeyBack) &&
                   ev->type == InputTypeShort) {
                    m->page = PageSignal;
                    finder_off = need = true;
                }
            } else if(ev->key == InputKeyBack) {
                consumed = false; /* leave via the navigation callback */
            } else if(ev->key == InputKeyRight && m->page < PageSignal) {
                do
                    m->page++;
                while(!has_page(m, m->page));
                need = true;
            } else if(ev->key == InputKeyLeft && m->page > PageInfo) {
                do
                    m->page--;
                while(!has_page(m, m->page));
                need = true;
            } else if(ev->key == InputKeyLeft && ev->type == InputTypeShort) {
                leave = true; /* Info page: back to the meter list */
            } else if(m->page == PageInfo) {
                if(ev->key == InputKeyOk && ev->type == InputTypeShort && m->telegram_count)
                    pin = true;
            } else if(m->page == PageData) {
                if(ev->key == InputKeyOk) {
                    /* Toggle decoded <-> raw, only when there is an APDU:
                     * short OK, or long OK on a locked meter, whose short
                     * OK opens key entry. */
                    InputType toggle = m->locked ? InputTypeLong : InputTypeShort;
                    if(m->locked && ev->type == InputTypeShort) {
                        key = true;
                    } else if(ev->type == toggle && m->apdu_len > 0) {
                        m->raw_view = !m->raw_view;
                        need = true;
                    }
                } else if(m->raw_view) {
                    need = step_scroll(&m->raw_scroll, raw_rows(m), ev->key);
                } else {
                    need = step_scroll(&m->scroll, m->lines, ev->key);
                }
            } else if(m->page == PageEnc) {
                if(ev->key == InputKeyOk)
                    key = m->enc_locked && ev->type == InputTypeShort;
                else
                    need = step_scroll(&m->enc_scroll, m->enc_lines, ev->key);
            } else if(m->page == PageHist) {
                if(!m->hist_text && (ev->key == InputKeyUp || ev->key == InputKeyDown)) {
                    unsigned ago =
                        water_history_step(&m->hist, m->hist_ago, ev->key == InputKeyUp);
                    if(ago) {
                        m->hist_ago = (uint8_t)ago;
                        need = true;
                    }
                }
            } else if(m->page == PageSignal) {
                if(ev->key == InputKeyOk && ev->type == InputTypeShort && m->telegram_count) {
                    m->page = PageFinder;
                    finder_on = need = true;
                }
            }
            if(m->page == PageHist && page != PageHist) {
                m->hist_text = "Reading...";
                history = true;
            }
        },
        need);
    /* Outside the model lock: the callback switches scenes. */
    if(leave) {
        if(dc->leave_cb) dc->leave_cb(dc->leave_ctx);
        return consumed;
    }
    if(history && dc->hist_cb) dc->hist_cb(dc->hist_ctx);
    if(pin && dc->pin_cb) dc->pin_cb(dc->pin_ctx);
    if(key && dc->key_cb) dc->key_cb(dc->key_ctx);
    if((finder_on || finder_off) && dc->finder_cb) dc->finder_cb(dc->finder_ctx, finder_on);
    return consumed;
}

/* ---------- Public API ---------- */

DetailCanvas* detail_canvas_alloc(void) {
    DetailCanvas* dc = malloc(sizeof(DetailCanvas));
    memset(dc, 0, sizeof(*dc));
    dc->view = view_alloc();
    view_allocate_model(dc->view, ViewModelTypeLocking, sizeof(DetailModelRef));
    view_set_context(dc->view, dc);
    view_set_draw_callback(dc->view, detail_view_draw);
    view_set_input_callback(dc->view, detail_view_input);
    return dc;
}

void detail_canvas_free(DetailCanvas* dc) {
    if(!dc) return;
    view_free(dc->view);
    free(dc);
}

/* On top of the two sizes: the View, its model's mutex and the block
 * headers. */
size_t detail_canvas_heap(void) {
    return sizeof(DetailCanvas) + sizeof(DetailModelRef) + 232;
}

size_t detail_canvas_model_size(void) {
    return sizeof(DetailModel);
}

void detail_canvas_set_model(DetailCanvas* dc, void* model) {
    with_view_model(
        dc->view,
        DetailModelRef * ref,
        {
            if(model) memset(model, 0, sizeof(DetailModel));
            ref->m = model;
        },
        false);
}

View* detail_canvas_get_view(DetailCanvas* dc) {
    return dc->view;
}

void detail_canvas_set_leave_callback(DetailCanvas* dc, DetailCanvasLeaveCb cb, void* ctx) {
    dc->leave_cb = cb;
    dc->leave_ctx = ctx;
}

void detail_canvas_set_pin_callback(DetailCanvas* dc, DetailCanvasPinCb cb, void* ctx) {
    dc->pin_cb = cb;
    dc->pin_ctx = ctx;
}

void detail_canvas_set_finder_callback(DetailCanvas* dc, DetailCanvasFinderCb cb, void* ctx) {
    dc->finder_cb = cb;
    dc->finder_ctx = ctx;
}

/* set_rows / set_raw reset the page to Info: tell the owner when that
 * closes an open finder. */
static void finder_closed(DetailCanvas* dc, bool was_open) {
    if(was_open && dc->finder_cb) dc->finder_cb(dc->finder_ctx, false);
}

void detail_canvas_set_key_callback(DetailCanvas* dc, DetailCanvasKeyCb cb, void* ctx) {
    dc->key_cb = cb;
    dc->key_ctx = ctx;
}

void detail_canvas_set_history_callback(DetailCanvas* dc, DetailCanvasHistoryCb cb, void* ctx) {
    dc->hist_cb = cb;
    dc->hist_ctx = ctx;
}

void detail_canvas_set_history_page(DetailCanvas* dc, bool present) {
    with_model(
        dc,
        {
            m->has_hist = present;
            if(!present && m->page == PageHist) m->page = PageData;
        },
        true);
}

void detail_canvas_set_history(DetailCanvas* dc, const WaterHistory* h, const char* text) {
    with_model(
        dc,
        {
            m->hist_text = text;
            if(!text) {
                m->hist = *h;
                m->hist_ago = (uint8_t)water_history_step(h, 0, true);
            }
        },
        true);
}

void detail_canvas_set_pinned(DetailCanvas* dc, bool pinned) {
    with_model(dc, { m->pinned = pinned; }, true);
}

static void copy_str(char* dst, size_t cap, const char* src) {
    strncpy(dst, src ? src : "", cap - 1);
    dst[cap - 1] = 0;
}

void detail_canvas_set_identity(DetailCanvas* dc, const char* model, const char* type_line) {
    with_model(
        dc,
        {
            copy_str(m->model, sizeof(m->model), model);
            copy_str(m->type_line, sizeof(m->type_line), type_line);
        },
        true);
}

void detail_canvas_set_header(
    DetailCanvas* dc,
    const char* id_line,
    const char* medium,
    int8_t rssi,
    uint32_t pkt,
    const char* badge,
    bool locked) {
    with_model(
        dc,
        {
            copy_str(m->id_line, sizeof(m->id_line), id_line);
            copy_str(m->medium, sizeof(m->medium), medium);
            copy_str(m->badge, sizeof(m->badge), badge);
            m->rssi = rssi;
            m->telegram_count = pkt;
            m->locked = locked;
        },
        true);
}

void detail_canvas_set_timing(DetailCanvas* dc, uint32_t interval_s, uint32_t since_s) {
    with_model(
        dc,
        {
            m->interval_s = interval_s;
            m->since_s = since_s;
        },
        true);
}

void detail_canvas_set_rssi_history(DetailCanvas* dc, const int8_t* rssi, size_t n) {
    if(!rssi) n = 0;
    if(n > RSSI_HIST_LEN) {
        rssi += n - RSSI_HIST_LEN; /* keep the newest */
        n = RSSI_HIST_LEN;
    }
    with_model(
        dc,
        {
            if(n) memcpy(m->rssi_hist, rssi, n);
            m->rssi_hist_len = (uint8_t)n;
        },
        true);
}

void detail_canvas_set_rows(DetailCanvas* dc, const DetailRow* rows, size_t n) {
    if(n > DETAIL_MAX_ROWS) n = DETAIL_MAX_ROWS;
    bool was_finder = false;
    with_model(
        dc,
        {
            was_finder = (m->page == PageFinder);
            for(size_t i = 0; i < n; i++)
                m->rows[i] = rows[i];
            m->row_count = n;
            m->scroll = 0;
            m->enc_scroll = 0;
            /* A new meter starts on the Info page in fields mode. */
            m->page = PageInfo;
            m->raw_view = false;
        },
        true);
    finder_closed(dc, was_finder);
}

void detail_canvas_set_raw(DetailCanvas* dc, const uint8_t* apdu, size_t apdu_len) {
    bool was_finder = false;
    with_model(
        dc,
        {
            was_finder = (m->page == PageFinder);
            size_t cap = sizeof(m->apdu);
            size_t n = (apdu && apdu_len) ? apdu_len : 0;
            if(n > cap) n = cap;
            if(n) memcpy(m->apdu, apdu, n);
            m->apdu_len = n;
            m->raw_scroll = 0;
            /* A new meter starts on the Info page in fields mode. */
            m->page = PageInfo;
            m->raw_view = false;
        },
        true);
    finder_closed(dc, was_finder);
}

void detail_canvas_update_data(
    DetailCanvas* dc,
    const DetailRow* rows,
    size_t n,
    const uint8_t* apdu,
    size_t apdu_len) {
    if(!rows) n = 0;
    if(n > DETAIL_MAX_ROWS) n = DETAIL_MAX_ROWS;
    with_model(
        dc,
        {
            for(size_t i = 0; i < n; i++)
                m->rows[i] = rows[i];
            m->row_count = n;
            size_t cap = sizeof(m->apdu);
            size_t len = (apdu && apdu_len) ? apdu_len : 0;
            if(len > cap) len = cap;
            if(len) memcpy(m->apdu, apdu, len);
            m->apdu_len = len;
            if(len == 0) m->raw_view = false;
            /* A shorter frame must not leave the view scrolled past its
             * end; draw_rows sees to the rows. */
            size_t max = detail_scroll_max(raw_rows(m));
            if(m->raw_scroll > max) m->raw_scroll = max;
        },
        true);
}

void detail_canvas_set_encrypted(
    DetailCanvas* dc,
    bool present,
    bool locked,
    const DetailRow* rows,
    size_t n) {
    if(!present || !rows) n = 0;
    if(n > DETAIL_ENC_ROWS) n = DETAIL_ENC_ROWS;
    with_model(
        dc,
        {
            m->has_enc = present;
            m->enc_locked = locked;
            for(size_t i = 0; i < n; i++)
                m->enc_rows[i] = rows[i];
            m->enc_count = n;
            if(!present && m->page == PageEnc) m->page = PageData;
        },
        true);
}

void detail_canvas_set_encrypted_value(DetailCanvas* dc, const char* label, const char* value) {
    with_model(
        dc,
        {
            for(size_t i = 0; i < m->enc_count; i++) {
                if(strcmp(m->enc_rows[i].label, label)) continue;
                copy_str(m->enc_rows[i].value, sizeof(m->enc_rows[i].value), value);
            }
        },
        true);
}
