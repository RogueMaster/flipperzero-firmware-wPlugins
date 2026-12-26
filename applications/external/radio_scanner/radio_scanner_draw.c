#include "radio_scanner_draw.h"
#include "ink/ink.h"

#include <stdio.h>

static float radio_scanner_level(float dbm) {
    return (dbm - RADIO_SCANNER_DBM_MIN) / (RADIO_SCANNER_DBM_MAX - RADIO_SCANNER_DBM_MIN);
}

void radio_scanner_draw(Canvas* canvas, uint32_t frequency, float rssi, float limit, bool scanning) {
    char text[24];

    canvas_clear(canvas);
    snprintf(text, sizeof(text), "Limit %d", (int)limit);
    ink_header_adjust(canvas, scanning ? "Scanning" : (rssi > limit) ? "Signal" : "Stopped", text);

    snprintf(
        text,
        sizeof(text),
        "%lu.%02lu",
        (unsigned long)(frequency / 1000000),
        (unsigned long)(frequency % 1000000 / 10000));
    ink_reading(canvas, 33, text, "MHz");

    ink_gauge(canvas, 2, 41, 80, radio_scanner_level(rssi), radio_scanner_level(limit));
    snprintf(text, sizeof(text), "%d dBm", (int)rssi);
    canvas_set_font(canvas, FontSecondary);
    canvas_draw_str_aligned(canvas, 126, 48, AlignRight, AlignBottom, text);

    ink_keys(canvas, "Lower", scanning ? "Stop" : "Scan", "Higher");
}
