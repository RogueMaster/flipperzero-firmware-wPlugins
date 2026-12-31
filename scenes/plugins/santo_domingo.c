/*
 * Santo Domingo integrated transit (Dominican Republic).
 *
 * Covers the MetroSD / SDGO MIFARE Classic 1K cards used on the Santo Domingo
 * Metro, OMSA buses and the Teleferico. A card carries two independent
 * products: a cash purse in Dominican pesos that is accepted network-wide, and
 * an optional bundle of Metro-only trips that counts down.
 *
 * Layout reverse engineered from a 29-dump differential set covering two cards
 * (issue #93, contributed by @DIVIADAR). The purse and the trip bundle are
 * confirmed against every dump; the per-tap log in sectors 8-11 is only partly
 * understood, so its entries are shown as raw values rather than invented
 * labels - see santo_domingo_add_taps().
 *
 * Keys: sector 0 is openable on every card seen so far (key A all zeroes, key B
 * 76 6E 87 3D 1A 3E), which is enough to recognise the card. Every other sector
 * is diversified per card, so reading the purse and trips needs a key file the
 * user has already recovered for that UID - same situation as SmartRider.
 */

#include "common/card_plugin.h"

#include <bit_lib.h>
#include <nfc/protocols/mf_classic/mf_classic.h>
#include <string.h>

#define TAG "Metroflip:Scene:SantoDomingo"

/* Purse: two records that alternate on every transaction. Each carries a
 * 16-bit counter that only ever grows, so the live balance is the record with
 * the higher counter. */
#define SD_PURSE_BLOCK_A 58
#define SD_PURSE_BLOCK_B 60
#define SD_PURSE_SEQ_OFF 4
#define SD_PURSE_VAL_OFF 10

/* The stored amount is 32 units per peso. */
#define SD_PURSE_UNITS_PER_PESO 32

/* Trip bundles: three product slots in sector 6, each 4 bytes
 * (8C <type> <trips remaining> <bundle size * 4>). */
#define SD_SLOT_MAGIC      0x8C
#define SD_SLOT_TYPE_TRIPS 0x04
#define SD_SLOT_TYPE_EMPTY 0x08
#define SD_SLOT_COUNT      3

static const uint8_t sd_slot_blocks[SD_SLOT_COUNT] = {24, 25, 26};

/* Per-tap log: four rotating entries, newest = highest sequence number. */
#define SD_TAP_COUNT   4
#define SD_TAP_SEQ_OFF 14
#define SD_TAP_VAL_OFF 4

static const uint8_t sd_tap_blocks[SD_TAP_COUNT] = {34, 37, 40, 42};

typedef struct {
    bool purse_valid;
    uint16_t purse_seq;
    uint16_t purse_raw;

    bool bundle_valid;
    uint8_t trips_remaining;
    uint8_t bundle_size;

    uint8_t tap_count;
    uint16_t tap_seq[SD_TAP_COUNT];
    uint8_t tap_val[SD_TAP_COUNT][3];
} SantoDomingoData;

/* Sector 0 holds the same issuer signature on every card seen, including the
 * hardened SDGO batch whose other sectors stay locked. */
static bool santo_domingo_signature_ok(const MfClassicData* data) {
    static const uint8_t sig_b1[] = {0x35, 0x80, 0x00, 0x00, 0x04, 0xD0, 0xFC, 0x40, 0x10, 0x06, 0x84, 0x03};
    static const uint8_t sig_b2[] = {0x34, 0x3F, 0x10, 0x00};

    if(!mf_classic_is_block_read(data, 1) || !mf_classic_is_block_read(data, 2)) return false;
    if(memcmp(data->block[1].data, sig_b1, sizeof(sig_b1)) != 0) return false;
    /* Bytes 12-13 of block 1 are card specific; 14-15 are part of the signature. */
    if(data->block[1].data[14] != 0x43 || data->block[1].data[15] != 0xF1) return false;
    return memcmp(data->block[2].data, sig_b2, sizeof(sig_b2)) == 0;
}

static void santo_domingo_parse_purse(SantoDomingoData* sd, const MfClassicData* data) {
    const uint8_t blocks[2] = {SD_PURSE_BLOCK_A, SD_PURSE_BLOCK_B};
    for(size_t i = 0; i < COUNT_OF(blocks); i++) {
        if(!mf_classic_is_block_read(data, blocks[i])) continue;
        const uint8_t* b = data->block[blocks[i]].data;
        uint16_t seq = bit_lib_bytes_to_num_be(b + SD_PURSE_SEQ_OFF, 2);
        /* Keep the newer of the two records. */
        if(sd->purse_valid && seq <= sd->purse_seq) continue;
        sd->purse_valid = true;
        sd->purse_seq = seq;
        sd->purse_raw = bit_lib_bytes_to_num_be(b + SD_PURSE_VAL_OFF, 2);
    }
}

static void santo_domingo_parse_bundle(SantoDomingoData* sd, const MfClassicData* data) {
    for(size_t i = 0; i < SD_SLOT_COUNT; i++) {
        uint8_t blk = sd_slot_blocks[i];
        if(!mf_classic_is_block_read(data, blk)) continue;
        const uint8_t* b = data->block[blk].data;
        if(b[0] != SD_SLOT_MAGIC || b[1] != SD_SLOT_TYPE_TRIPS) continue;

        /* Two slots hold the same bundle and alternate on each tap, so the
         * stale one still shows the pre-tap count. Trips only ever count
         * down within a bundle, so the lower of the two is current. A reload
         * writes a fresh higher count to one slot first, and until the next
         * tap rewrites the other this will report the old, lower figure. */
        if(sd->bundle_valid && b[2] >= sd->trips_remaining) continue;
        sd->bundle_valid = true;
        sd->trips_remaining = b[2];
        sd->bundle_size = b[3] / 4;
    }
}

static void santo_domingo_parse_taps(SantoDomingoData* sd, const MfClassicData* data) {
    for(size_t i = 0; i < SD_TAP_COUNT; i++) {
        uint8_t blk = sd_tap_blocks[i];
        if(!mf_classic_is_block_read(data, blk)) continue;
        const uint8_t* b = data->block[blk].data;
        uint16_t seq = bit_lib_bytes_to_num_be(b + SD_TAP_SEQ_OFF, 2);
        if(seq == 0) continue;

        uint8_t pos = sd->tap_count;
        /* Insert newest first. */
        while(pos > 0 && sd->tap_seq[pos - 1] < seq) {
            if(pos < SD_TAP_COUNT) {
                sd->tap_seq[pos] = sd->tap_seq[pos - 1];
                memcpy(sd->tap_val[pos], sd->tap_val[pos - 1], 3);
            }
            pos--;
        }
        if(pos >= SD_TAP_COUNT) continue;
        sd->tap_seq[pos] = seq;
        memcpy(sd->tap_val[pos], b + SD_TAP_VAL_OFF, 3);
        if(sd->tap_count < SD_TAP_COUNT) sd->tap_count++;
    }
}

static bool santo_domingo_parse(SantoDomingoData* sd, const MfClassicData* data) {
    if(data->type != MfClassicType1k) {
        FURI_LOG_E(TAG, "Not a 1K card");
        return false;
    }
    if(!santo_domingo_signature_ok(data)) {
        FURI_LOG_E(TAG, "Sector 0 signature missing");
        return false;
    }

    memset(sd, 0, sizeof(*sd));
    santo_domingo_parse_purse(sd, data);
    santo_domingo_parse_bundle(sd, data);
    santo_domingo_parse_taps(sd, data);
    return true;
}

static void santo_domingo_add_taps(View* view, const SantoDomingoData* sd) {
    if(sd->tap_count == 0) return;

    /* Each entry carries a 3-byte field that changes on every tap but does not
     * track the dump dates in the sample set, so it is shown raw instead of
     * being presented as a date. */
    uint8_t p = metroflip_card_view_add_page(view, "Recent Taps");
    if(p == UINT8_MAX) return;

    char val[METROFLIP_CARD_VIEW_VALUE_LEN];
    char label[METROFLIP_CARD_VIEW_HEADER_LEN];
    for(uint8_t i = 0; i < sd->tap_count; i++) {
        snprintf(label, sizeof(label), "Tap %u", (unsigned)(i + 1));
        snprintf(
            val,
            sizeof(val),
            "#%u  %02X%02X%02X",
            (unsigned)(sd->tap_seq[i] / 16),
            sd->tap_val[i][0],
            sd->tap_val[i][1],
            sd->tap_val[i][2]);
        metroflip_card_view_add_field(view, p, label, val, false);
    }
}

static bool santo_domingo_show(View* view, const NfcDeviceData* device_data) {
    const MfClassicData* data = device_data;
    SantoDomingoData sd;
    if(!santo_domingo_parse(&sd, data)) return false;


    char val[METROFLIP_CARD_VIEW_VALUE_LEN];
    uint8_t p = metroflip_card_view_add_page(view, "Card Info");

    metroflip_card_view_add_field(view, p, "Network", "Santo Domingo", false);

    if(data->iso14443_3a_data && data->iso14443_3a_data->uid_len > 0) {
        size_t uid_len = data->iso14443_3a_data->uid_len;
        const uint8_t* uid = data->iso14443_3a_data->uid;
        size_t written = 0;
        for(size_t i = 0; i < uid_len && written + 2 < sizeof(val); i++) {
            written += snprintf(val + written, sizeof(val) - written, "%02X", uid[i]);
        }
        metroflip_card_view_add_field(view, p, "Serial", val, false);
    }

    if(sd.purse_valid) {
        /* 32 units per peso, shown to the centavo. */
        uint32_t centavos = ((uint32_t)sd.purse_raw * 100) / SD_PURSE_UNITS_PER_PESO;
        snprintf(
            val,
            sizeof(val),
            "RD$ %lu.%02lu",
            (unsigned long)(centavos / 100),
            (unsigned long)(centavos % 100));
        metroflip_card_view_add_field(view, p, "Balance", val, true);
    } else {
        metroflip_card_view_add_field(view, p, "Balance", "Locked", false);
    }

    if(sd.bundle_valid) {
        snprintf(
            val,
            sizeof(val),
            "%u of %u",
            (unsigned)sd.trips_remaining,
            (unsigned)sd.bundle_size);
        metroflip_card_view_add_field(view, p, "Metro Trips", val, true);
    }

    /* Fares, so a balance means something without looking them up. */
    p = metroflip_card_view_add_page(view, "Fares");
    metroflip_card_view_add_field(view, p, "Metro", "RD$ 20.00", false);
    metroflip_card_view_add_field(view, p, "OMSA Bus", "RD$ 35.00", false);
    metroflip_card_view_add_field(view, p, "Teleferico", "RD$ 35.00", false);
    if(sd.purse_valid) {
        uint32_t centavos = ((uint32_t)sd.purse_raw * 100) / SD_PURSE_UNITS_PER_PESO;
        snprintf(val, sizeof(val), "%lu", (unsigned long)(centavos / 2000));
        metroflip_card_view_add_field(view, p, "Metro rides", val, false);
    }

    santo_domingo_add_taps(view, &sd);

    return true;
}

const CardPlugin card_plugin = {
    .title = "Santo Domingo",
    .protocol = NfcProtocolMfClassic,
    .show = santo_domingo_show,
};
