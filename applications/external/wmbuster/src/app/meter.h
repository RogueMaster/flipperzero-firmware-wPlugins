#pragma once
/* One row of the meter table. No furi includes, so the meters.csv codec
 * (meters_store.c) builds in the host tests. */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "meter_interval.h"
#include "rssi_hist.h"

#define WMBUS_MAX_METERS 32
/* The longest telegram a row keeps: the L byte counts up to 255 after it. */
#define WMBUS_FRAME_MAX  256

/* A meter can send under one ID both in clear and encrypted (meter_kinds.h). */
typedef enum {
    MeterKindClear = 0,
    MeterKindEncrypted,
    MeterKind_Count,
} MeterKind;

/* A telegram as received, from the L byte on, without the CRCs of the link
 * layer; an encrypted one stays encrypted. `data` belongs to the row. */
typedef struct {
    uint8_t* data; /* NULL = no block */
    uint16_t len; /* 0 = none, or no memory for it */
    uint16_t cap; /* bytes allocated */
} MeterFrame;

/* `frames` belong to the row and their data moves when a telegram needs more
 * room, so `a = *b` gives a struct that points into the other row: copy with
 * wmbus_meter_assign. A row is paid for 32 times. */
typedef struct {
    uint32_t id; /* device id (binary or BCD as transmitted) */
    uint16_t manuf; /* M field */
    uint8_t version; /* of the sender, as `medium` */
    uint8_t medium;
    int8_t rssi;
    RssiHist rssi_hist; /* last RSSI_HIST_LEN rssi values, for the sparkline */
    /* Type of the meter a radio module (type 0x37) sends for, from the long
     * TPL header; 0 = none. Not saved to meters.csv: taken from the saved
     * telegram on loading (wmbus_telegram_restore_inner). */
    uint8_t inner_medium;
    uint32_t last_seen_tick;
    /* Per kind, as the two are sent seconds apart. */
    MeterGaps gaps[MeterKind_Count]; /* gaps between packets, this session only */
    uint32_t interval_s[MeterKind_Count]; /* learned transmit interval, 0 = unknown */
    uint32_t last_rtc; /* RTC Unix time of the last packet, 0 = unknown */
    uint32_t telegram_count; /* of both kinds */
    uint32_t enc_count; /* the encrypted ones among them */
    /* The latest encrypted telegram; `decrypted_ok` is about the one kept in
     * `frames` (wmbus_meter_keeps_frame). */
    bool decrypted_ok : 1;
    bool have_key     : 1; /* a key for this meter is present in the store */
    bool opened       : 1; /* decrypted_ok, and that in this session */
    bool restored     : 1; /* loaded from meters.csv, not heard this session */
    /* The latest telegram of each kind. We keep them with the meter, so a page
     * opens at once with what was heard, and only then decode them: the
     * drivers are not in memory before that. */
    MeterFrame frames[MeterKind_Count];
} WmbusMeter;

/* One in clear was heard: the Data page is about that one. */
static inline bool meter_has_clear(const WmbusMeter* m) {
    return m->telegram_count > m->enc_count;
}

/* The type to show for a sender: a radio module's meter, if it names one. */
static inline uint8_t wmbus_shown_medium(uint8_t medium, uint8_t inner_medium) {
    return (medium == 0x37 && inner_medium) ? inner_medium : medium;
}

/* The type to show for the meter. `medium` stays what the link header says. */
static inline uint8_t meter_shown_medium(const WmbusMeter* m) {
    return wmbus_shown_medium(m->medium, m->inner_medium);
}
