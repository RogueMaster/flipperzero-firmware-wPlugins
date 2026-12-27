// The node store: every node ever heard, on the SD card, past the few dozen the app keeps in
// memory. A node pushed out of memory is written here; one that comes back gets its names
// position, metrics and key from here; and each records the quarter hours of today it was
// heard in, for the crowd gauge.
//
// /ext/apps_data/meshtastic/nodes.db: a 16-byte header ("MTND", version 2, slot count,
// record size), then MT_STORE_SLOTS records of MT_STORE_RECORD bytes, at the slot of their
// node number's hash or the next free one after it. All numbers little-endian. (Version 1
// had 64-byte records, the first 64 bytes of these: a version 1 file is grown when opened.)
// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define MT_STORE_SLOTS     4096
#define MT_STORE_VERSION   2
#define MT_STORE_RECORD    128
#define MT_STORE_RECORD_V1 64
#define MT_STORE_HEADER    16
#define MT_STORE_BINS      96 // quarter hours in a day

// Which metrics a node has reported (MtNode.metrics): a field it never sent is not shown.
#define MT_METRIC_BATTERY     (1u << 0)
#define MT_METRIC_VOLTAGE     (1u << 1)
#define MT_METRIC_CH_UTIL     (1u << 2)
#define MT_METRIC_AIR_UTIL    (1u << 3)
#define MT_METRIC_TEMPERATURE (1u << 4)
#define MT_METRIC_HUMIDITY    (1u << 5)
#define MT_METRIC_PRESSURE    (1u << 6)

typedef struct __attribute__((packed)) {
    uint32_t num; // 0: an empty slot
    uint32_t last_heard; // epoch seconds, as the radio said
    uint16_t day; // the Flipper's local day (days since 1970) that bins are for
    int8_t hops_away;
    uint8_t flags; // MT_STORE_*
    uint8_t bins[MT_STORE_BINS / 8]; // a bit for each quarter hour of `day` it was heard in
    char short_name[5];
    char long_name[25];
    int32_t latitude_i;
    int32_t longitude_i;
    int8_t snr;
    uint8_t metrics; // the MT_METRIC_ bits of the metrics below it has reported
    // (version 2 from here)
    uint32_t last_direct; // epoch seconds it was last heard straight; 0 = never
    float voltage;
    float channel_utilization;
    float air_util_tx;
    float temperature;
    float relative_humidity;
    float barometric_pressure;
    uint8_t battery_level; // 0-100, 101 = powered
    uint8_t key_fp[3]; // with MT_STORE_HAS_KEY: the start of its public key's SHA-256
    // its names with their emoji (the pairs mt_text.h describes); "" when they have none
    char short_emoji[5];
    char long_emoji[25];
    uint8_t reserved[2];
} MtStoreRecord;

#define MT_STORE_HAS_POSITION (1 << 0)
#define MT_STORE_FAVORITE     (1 << 1)
#define MT_STORE_NAMED        (1 << 2) // its names are its own, not made from its number
#define MT_STORE_HAS_KEY      (1 << 3)

_Static_assert(sizeof(MtStoreRecord) == MT_STORE_RECORD, "a record is 128 bytes");

// The slot a node number starts its search at.
uint32_t mt_store_home(uint32_t num);

// Merges what is known now into what the store had (the newer of each): bins of the same
// day are joined, of a newer day replace; a metric `now` has reported replaces the stored
// one, one it has not is kept.
void mt_store_merge(MtStoreRecord* into, const MtStoreRecord* now);
