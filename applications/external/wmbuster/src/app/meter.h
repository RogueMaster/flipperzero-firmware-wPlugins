#pragma once
/* One row of the meter table. No furi includes, so the meters.csv codec
 * (meters_store.c) builds in the host tests. */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "../drivers/engine/driver.h"
#include "meter_interval.h"
#include "rssi_hist.h"

#define WMBUS_MAX_METERS     32
/* The value of a row, as wmbus_text_summary takes it from the text. */
#define WMBUS_VALUE_LEN      32
/* What a row keeps of its telegram at most; the text with its NUL. */
#define WMBUS_APDU_MAX       80
#define WMBUS_TEXT_MAX       200
#define WMBUS_METER_DATA_MAX (WMBUS_APDU_MAX + WMBUS_TEXT_MAX)

/* A meter can send under one ID both in clear and encrypted (meter_kinds.h). */
typedef enum {
    MeterKindClear = 0,
    MeterKindEncrypted,
    MeterKind_Count,
} MeterKind;

/* The meter's latest encrypted telegram, kept whatever the row shows. */
typedef struct {
    /* Bits, here and in WmbusMeter: a row is paid for 32 times. */
    bool heard        : 1; /* one was heard, now or in an earlier session */
    bool decrypted_ok : 1;
    bool have_key     : 1;
    bool has_status   : 1;
    uint8_t status; /* TPL status byte, sent in clear */
    uint8_t mode; /* security mode, 0 = not heard this session */
    uint8_t version; /* the sender's, as `medium` */
    uint8_t medium;
    uint8_t ci;
    WmbusDriverAddr drv; /* WmbusTelegram.drv; may differ from the row's */
} MeterEncrypted;

/* `data` belongs to the row and moves when a telegram needs more room, so
 * `a = *b` gives a struct that points into the other row: copy with
 * wmbus_meter_copy. */
typedef struct {
    uint32_t id; /* device id (binary or BCD as transmitted) */
    uint16_t manuf; /* M field */
    uint8_t version;
    uint8_t medium;
    int8_t rssi;
    RssiHist rssi_hist; /* last RSSI_HIST_LEN rssi values, for the sparkline */
    /* Type of the meter a radio module (type 0x37) sends for, from the long
     * TPL header; 0 = none. Not saved to meters.csv. */
    uint8_t inner_medium;
    uint32_t last_seen_tick;
    /* Per kind, as the two are sent seconds apart. */
    MeterGaps gaps[MeterKind_Count]; /* gaps between packets, this session only */
    uint32_t interval_s[MeterKind_Count]; /* learned transmit interval, 0 = unknown */
    uint32_t last_rtc; /* RTC Unix time of the last packet, 0 = unknown */
    uint32_t telegram_count;
    MeterEncrypted enc;
    /* WmbusTelegram.drv of the telegram the row shows. Not saved to
     * meters.csv: a restored row has the sender's address here. */
    WmbusDriverAddr drv;
    /* These four describe the telegram the row shows. */
    bool encrypted    : 1;
    bool decrypted_ok : 1;
    bool have_key     : 1; /* a key for this meter is present in the store */
    bool has_status   : 1; /* it had a TPL status byte */
    bool restored     : 1; /* loaded from meters.csv, not heard this session */

    /* Per-meter snapshot of the most recent telegram. We keep these next
     * to the meter row (instead of a single global "last") so the Detail
     * view always shows data for the meter the user actually selected,
     * even when other meters are transmitting simultaneously. */
    uint8_t ci;
    uint8_t status; /* TPL status byte; not saved to meters.csv */
    uint8_t apdu_len;
    /* The APDU (apdu_len bytes) and the decoded text behind it, in a block
     * of their real length: meter_data.h. NULL = neither. */
    uint16_t data_cap; /* bytes allocated */
    uint8_t* data;
} WmbusMeter;

static inline const uint8_t* meter_apdu(const WmbusMeter* m) {
    return m->data;
}

/* Never NULL. */
static inline const char* meter_text(const WmbusMeter* m) {
    return m->data ? (const char*)m->data + m->apdu_len : "";
}

/* The type to show for the meter. `medium` stays what the link header says. */
static inline uint8_t meter_shown_medium(const WmbusMeter* m) {
    return (m->medium == 0x37 && m->inner_medium) ? m->inner_medium : m->medium;
}
