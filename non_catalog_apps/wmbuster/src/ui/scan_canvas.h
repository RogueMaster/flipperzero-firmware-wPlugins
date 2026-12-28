/* Custom canvas widget for the meter list. Stock Submenu can't render
 * signal bars or right-aligned values, so this widget owns its own
 * cursor / scroll / row data and is mutated only on the GUI thread. */

#pragma once

#include <gui/view.h>
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

#include "../app/meter_kinds.h"

typedef struct ScanCanvas ScanCanvas;

/* `meter_idx` is the index into WmbusApp::meters.rows[] passed to the on-tap
 * callback. */
typedef struct {
    uint16_t meter_idx;
    int8_t rssi;
    bool pinned; /* favourite: drawn with a pin mark         */
    bool restored; /* from meters.csv, not heard: clock mark  */
    uint8_t lock; /* MeterLock */
    char name[5]; /* type "Heat" or manufacturer "TCH"       */
    char id[5]; /* last four hex digits                    */
    char value[16]; /* short reading, e.g. "381.6 m3", or ENC  */
} ScanRow;

/* Where the list stands. */
typedef struct {
    size_t cursor; /* selected row */
    size_t scroll; /* topmost visible row */
} ScanPosition;

ScanCanvas* scan_canvas_alloc(void);
void scan_canvas_free(ScanCanvas* sc);
View* scan_canvas_get_view(ScanCanvas* sc);
/* Heap that scan_canvas_alloc takes; the model comes on top. */
size_t scan_canvas_heap(void);

/* Lends the screen its model, scan_canvas_model_size bytes, which this
 * clears; NULL takes it back. Without one the screen is empty and ignores what
 * it is given. */
size_t scan_canvas_model_size(void);
void scan_canvas_set_model(ScanCanvas* sc, void* model);

/* The selected and the topmost row, to carry them over to the next
 * model. The next scan_canvas_fill_rows limits them to the rows there
 * are. */
ScanPosition scan_canvas_get_position(ScanCanvas* sc);
void scan_canvas_set_position(ScanCanvas* sc, ScanPosition pos);

/* OK-tap callback. ctx is the user-supplied pointer set previously. */
typedef void (*ScanCanvasTapCb)(void* ctx, uint16_t meter_idx);
void scan_canvas_set_tap_callback(ScanCanvas* sc, ScanCanvasTapCb cb, void* ctx);

/* The footer buttons: Left opens the settings, Right switches the name
 * column between type and manufacturer. */
typedef enum {
    ScanButtonConfig,
    ScanButtonName
} ScanButton;
typedef void (*ScanCanvasButtonCb)(void* ctx, ScanButton button);
void scan_canvas_set_button_callback(ScanCanvas* sc, ScanCanvasButtonCb cb, void* ctx);

/* Replace the row set in place, with no second copy of it in RAM: `fill`
 * writes up to WMBUS_MAX_METERS rows straight into the widget's model,
 * under its lock, and returns how many it wrote. */
typedef size_t (*ScanCanvasFillCb)(ScanRow* rows, void* ctx);
void scan_canvas_fill_rows(ScanCanvas* sc, ScanCanvasFillCb fill, void* ctx);

/* Set the header's left text and what the name column shows. A frequency at
 * the start of `band` ("868.95 T+C INT") is left out when there is no room
 * for it. `total_telegrams` is shown after the meter count, behind a packet
 * mark, so the user sees the radio is still receiving even after the meter
 * table fills. `empty_text`, a string constant, is shown centred when the
 * list has no rows. */
void scan_canvas_set_meta(
    ScanCanvas* sc,
    const char* band,
    bool show_brand,
    uint32_t total_telegrams,
    const char* empty_text);
