#pragma once

/*
 * One measured channel per screen column: the trace is exactly as wide as the
 * display, so no RF measurement is wasted on off-screen channels.
 */
#define NUM_CHANNELS   128
/* Channels are visited interleaved (chunk by chunk) so that a short burst is
 * spread over the whole trace instead of hitting a single contiguous region. */
#define NUM_CHUNKS     8
#define CHUNK_SIZE     (NUM_CHANNELS / NUM_CHUNKS)
/* Column that corresponds exactly to the center frequency */
#define CENTER_CHANNEL (NUM_CHANNELS / 2)

// Screen coordinates
#define FREQ_BOTTOM_Y     50
#define FREQ_START_X      14
// Length of the drawn frequency axis (labels sit on the ticks at x=14/64/114)
#define FREQ_LENGTH_X     102
// Distance in pixels (= channels) between the left/right labels and the center
#define FREQ_HALF_SPAN_PX 50
// dBm threshold to show peak value
#define PEAK_THRESHOLD    -85

/*
 * The scale has a major tick every 25 px and the left/right labels are
 * 50 px away from the center, so one pixel must be exactly span / 100:
 *
 * ultrawide mode: 80 MHz between labels, 800 kHz per channel
 * wide mode (default): 20 MHz between labels, 200 kHz per channel
 * narrow mode: 4 MHz between labels, 40 kHz per channel
 * ultranarrow mode: 2 MHz between labels, 20 kHz per channel
 * precise mode: 400 kHz between labels, 4 kHz per channel
 */
#define WIDE        0
#define NARROW      1
#define ULTRAWIDE   2
#define ULTRANARROW 3
#define PRECISE     4

/* channel spacing in Hz (span / 100, so the trace matches the scale) */
#define WIDE_SPACING        200000
#define NARROW_SPACING      40000
#define ULTRAWIDE_SPACING   800000
#define ULTRANARROW_SPACING 20000
#define PRECISE_SPACING     4000

/* vertical scrolling */
#define VERTICAL_SHORT_STEP 16
#define MAX_VSCROLL         120
#define MIN_VSCROLL         0
#define DEFAULT_VSCROLL     48

/* frequencies in KHz */
#define DEFAULT_FREQ     440000
#define WIDE_STEP        5000
#define NARROW_STEP      1000
#define ULTRAWIDE_STEP   20000
#define ULTRANARROW_STEP 500
#define PRECISE_STEP     100

/* margin in KHz */
#define WIDE_MARGIN        13000
#define NARROW_MARGIN      3000
#define ULTRAWIDE_MARGIN   42000
#define ULTRANARROW_MARGIN 1000
#define PRECISE_MARGIN     200

/* frequency bands supported by device */
#define BAND_300 0
#define BAND_400 1
#define BAND_900 2

/* band limits in KHz */
#define MIN_300 281000
#define CEN_300 315000
#define MAX_300 361000
#define MIN_400 378000
#define CEN_400 435000
#define MAX_400 481000
#define MIN_900 749000
#define CEN_900 855000
#define MAX_900 962000

/* band transition points in KHz */
#define EDGE_400 369000
#define EDGE_900 615000

#define UPPER(a, b, c) ((((a) - (b) + ((c) / 2)) / (c)) * (c))
#define LOWER(a, b, c) ((((a) + (b)) / (c)) * (c))

/* Modulation references (long press OK) */
#define DEFAULT_MODULATION 0 /* RBW matched to the span, standard AGC */
#define NARROW_MODULATION  1 /* 58 kHz RBW everywhere, high-sensitivity AGC */

/*
 * Trace encoding: (dBm + 138) * 2, i.e. 0.5 dB per step, the native CC1101
 * RSSI resolution.  0 is reserved for "no measurement" (channel outside the
 * bands the radio can tune), which is drawn as an empty column.
 */
#define RSSI_DEC_NO_DATA   0
#define RSSI_DEC_TO_DBM(d) (((float)(d) / 2.0f) - 138.0f)
