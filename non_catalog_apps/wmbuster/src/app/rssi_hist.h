/* Per-meter RSSI history for the detail-page sparkline, and the finder tone.
 *
 * Plain C with no furi dependencies so the host tests can build it.
 * The ring buffer is meant to live inside WmbusMeter: a zeroed struct is
 * an empty history, so meters_db's memset on insert/evict resets it. */

#pragma once

#include <stddef.h>
#include <stdint.h>

/* One sample per accepted telegram. The detail Signal page shows as
 * many of the newest as fit across the screen (4 px per sample, 31). */
#define RSSI_HIST_LEN 32

/* Smallest dB range the sparkline spans. A steady signal with 1-2 dB of
 * jitter then draws as a near-flat line instead of filling the height. */
#define RSSI_SPARK_MIN_SPAN_DB 12

typedef struct {
    int8_t v[RSSI_HIST_LEN];
    uint8_t head; /* index of the next write */
    uint8_t len; /* samples stored, <= RSSI_HIST_LEN */
} RssiHist;

/* Append a sample, overwriting the oldest one when full. */
void rssi_hist_push(RssiHist* h, int8_t rssi);

/* Copy up to `cap` of the newest samples into `out`, oldest first.
 * Returns the number copied. */
size_t rssi_hist_copy(const RssiHist* h, int8_t* out, size_t cap);

/* Map `n` samples to bar heights 0..height-1 (0 = weakest in view).
 * Autoscales to the samples' min..max, widened symmetrically to at least
 * RSSI_SPARK_MIN_SPAN_DB. Does nothing when n == 0 or height == 0. */
void rssi_spark_scale(const int8_t* v, size_t n, uint8_t height, uint8_t* y_out);

/* Finder-mode tone for a packet at `rssi` dBm: one semitone per
 * RSSI_FINDER_DB_PER_STEP dB, RSSI_FINDER_BASE_HZ at RSSI_FINDER_MIN_DBM,
 * clamped to RSSI_FINDER_MIN_DBM..RSSI_FINDER_MAX_DBM (440..3323 Hz). */
#define RSSI_FINDER_MIN_DBM     (-110)
#define RSSI_FINDER_MAX_DBM     (-40)
#define RSSI_FINDER_DB_PER_STEP 2
#define RSSI_FINDER_BASE_HZ     440
uint16_t rssi_finder_hz(int8_t rssi);
