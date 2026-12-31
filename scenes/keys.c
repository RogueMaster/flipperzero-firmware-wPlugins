#include "../metroflip_i.h"
#include "keys.h"
#include <bit_lib.h>
#include <nfc/protocols/mf_classic/mf_classic.h>
#include <nfc/protocols/mf_classic/mf_classic_poller.h>
#include <nfc/nfc.h>
#include <nfc/protocols/mf_classic/mf_classic_poller_sync.h>
#include <nfc/protocols/iso14443_3a/iso14443_3a_poller_sync.h>
#include "../api/metroflip/metroflip_api.h"
#include <string.h>

#define TAG "keys_check"

// Generic key-based verification: auth a sector key (live) or compare trailer key (loaded)
static bool verify_mfc_key(
    Nfc* nfc,
    MfClassicData* mfc_data,
    bool data_loaded,
    uint64_t expected_key,
    uint8_t sector,
    uint8_t block_offset) {
    if(!data_loaded) {
        uint8_t block = mf_classic_get_first_block_num_of_sector(sector) + block_offset;
        MfClassicKey key = {0};
        bit_lib_num_to_bytes_be(expected_key, COUNT_OF(key.data), key.data);
        MfClassicAuthContext auth_ctx;
        return mf_classic_poller_sync_auth(nfc, block, &key, MfClassicKeyTypeA, &auth_ctx) ==
               MfClassicErrorNone;
    } else {
        MfClassicSectorTrailer* sec_tr = mf_classic_get_sector_trailer_by_sector(mfc_data, sector);
        return sec_tr && bit_lib_bytes_to_num_be(sec_tr->key_a.data, 6) == expected_key;
    }
}

// Table of simple key-check cards (key + sector + block offset)
typedef struct {
    CardType type;
    uint64_t key;
    uint8_t sector;
    uint8_t block_offset;
} SimpleCardCheck;

static const SimpleCardCheck simple_checks[] = {
    {CARD_TYPE_BIP, 0x3a42f33af429, 0, 0},
    {CARD_TYPE_METROMONEY, 0x9C616585E26D, 1, 1},
    {CARD_TYPE_SMARTRIDER, 0x2031D1E57A3B, 0, 1},
    {CARD_TYPE_CHARLIECARD, 0x5EC39B022F2B, 1, 1},
};

// Two Cities: a Plantain and a Troika in one card. It takes both keys to recognise it, since
// Plantain cards have the first one and Troika cards have the second one
static bool two_cities_verify(Nfc* nfc, MfClassicData* mfc_data, bool data_loaded) {
    return verify_mfc_key(nfc, mfc_data, data_loaded, 0xe56ac127dd45, 4, 0) &&
           verify_mfc_key(nfc, mfc_data, data_loaded, 0x2aa05ed1856f, 2, 0);
}

// Troika: same key, different sector for 1k vs 4k
static bool troika_verify(Nfc* nfc, MfClassicData* mfc_data, bool data_loaded) {
    const uint64_t troika_key = 0x08b386463229;
    return verify_mfc_key(nfc, mfc_data, data_loaded, troika_key, 11, 0) ||
           verify_mfc_key(nfc, mfc_data, data_loaded, troika_key, 8, 0);
}

// Each card of these has keys of its own, but they all have the same bytes in block 1
static const struct {
    CardType type;
    uint8_t offset;
    uint8_t size;
    uint8_t bytes[11];
} signatures[] = {
    // The go card and the other cards of the Nextfare system
    {CARD_TYPE_GOCARD, 1, 8, {0x16, 0x18, 0x1A, 0x1B, 0x1C, 0x1D, 0x1E, 0x1F}},
    {CARD_TYPE_OVC, 0, 11, {0x84, 0, 0, 0, 0x06, 0x03, 0xA0, 0, 0x13, 0xAE, 0xE4}},
};

// RENFE Suma 10
static const uint64_t renfe_suma10_keys[] = {0xA8844B0BCA06, 0xCB5ED0E57B08};

static bool renfe_suma10_verify(Nfc* nfc, MfClassicData* mfc_data, bool data_loaded) {
    if(!data_loaded) {
        // Live: try authenticating with either RENFE key
        return verify_mfc_key(nfc, mfc_data, false, renfe_suma10_keys[0], 0, 0) ||
               verify_mfc_key(nfc, mfc_data, false, renfe_suma10_keys[1], 1, 0);
    }

    if(!mfc_data) return false;

    // Check Mobilis pattern in block 12: 81 F8 01 02
    if(mf_classic_is_block_read(mfc_data, 12)) {
        const uint8_t* b12 = mfc_data->block[12].data;
        if(b12[0] == 0x81 && b12[1] == 0xF8 && b12[2] == 0x01 && b12[3] == 0x02) return true;
    }

    // Check for RENFE keys in sector trailers
    bool has_key0 = false, has_key1 = false;
    MfClassicSectorTrailer* st0 = mf_classic_get_sector_trailer_by_sector(mfc_data, 0);
    if(st0) has_key0 = bit_lib_bytes_to_num_be(st0->key_a.data, 6) == renfe_suma10_keys[0];
    MfClassicSectorTrailer* st1 = mf_classic_get_sector_trailer_by_sector(mfc_data, 1);
    if(st1) has_key1 = bit_lib_bytes_to_num_be(st1->key_a.data, 6) == renfe_suma10_keys[1];

    if(has_key0 && has_key1) return true;

    // Check block 5 RENFE value pattern: 01 00 00 00
    bool has_b5 = mfc_data->block[5].data[0] == 0x01 && mfc_data->block[5].data[1] == 0x00 &&
                  mfc_data->block[5].data[2] == 0x00 && mfc_data->block[5].data[3] == 0x00;

    if((has_key0 || has_key1) && has_b5) return true;

    // Check any RENFE key in first 4 sectors
    for(uint8_t s = 0; s < 4; s++) {
        MfClassicSectorTrailer* st = mf_classic_get_sector_trailer_by_sector(mfc_data, s);
        if(!st) continue;
        uint64_t k = bit_lib_bytes_to_num_be(st->key_a.data, 6);
        for(size_t i = 0; i < COUNT_OF(renfe_suma10_keys); i++) {
            if(k == renfe_suma10_keys[i]) return true;
        }
    }

    return false;
}

/* Santo Domingo (Dominican Republic) integrated transit.
 *
 * Sector 0 carries the same issuer signature on every card seen, and its key B
 * is shared across cards; every other sector is diversified per card. Live
 * detection therefore authenticates sector 0 with that key B, while a saved
 * dump is matched on the signature itself, which is stronger. */
static const uint64_t santo_domingo_sector0_key_b = 0x766E873D1A3E;

static bool santo_domingo_verify(Nfc* nfc, MfClassicData* mfc_data, bool data_loaded) {
    if(!data_loaded) {
        uint8_t block = mf_classic_get_first_block_num_of_sector(0);
        MfClassicKey key = {0};
        bit_lib_num_to_bytes_be(santo_domingo_sector0_key_b, COUNT_OF(key.data), key.data);
        MfClassicAuthContext auth_ctx;
        return mf_classic_poller_sync_auth(nfc, block, &key, MfClassicKeyTypeB, &auth_ctx) ==
               MfClassicErrorNone;
    }

    if(!mfc_data) return false;
    if(!mf_classic_is_block_read(mfc_data, 1) || !mf_classic_is_block_read(mfc_data, 2)) {
        return false;
    }

    static const uint8_t sig_b1[] =
        {0x35, 0x80, 0x00, 0x00, 0x04, 0xD0, 0xFC, 0x40, 0x10, 0x06, 0x84, 0x03};
    static const uint8_t sig_b2[] = {0x34, 0x3F, 0x10, 0x00};
    const uint8_t* b1 = mfc_data->block[1].data;

    /* Bytes 12-13 of block 1 are card specific, the rest is fixed. */
    return memcmp(b1, sig_b1, sizeof(sig_b1)) == 0 && b1[14] == 0x43 && b1[15] == 0xF1 &&
           memcmp(mfc_data->block[2].data, sig_b2, sizeof(sig_b2)) == 0;
}

// All RENFE cards have this key A in sector 2
#define RENFE_SECTOR_2_KEY 0x749934CC8ED3

// RENFE Regular, for dumps without the key: the network and the title of the cards seen so far
static bool renfe_regular_verify(const MfClassicData* mfc_data) {
    if(!mfc_data) return false;

    const uint8_t* network = mfc_data->block[2].data;
    const uint8_t* title = mfc_data->block[8].data;
    return (network[2] == 0x5C && network[3] == 0x9F) || (title[0] == 0x81 && title[1] == 0xE2);
}

static const struct {
    const char* plugin;
    const char* popup_text;
} card_types[] = {
    [CARD_TYPE_BIP] = {"bip", "Bip!\ndetected!"},
    [CARD_TYPE_METROMONEY] = {"metromoney", "MetroMoney\ndetected!"},
    [CARD_TYPE_CHARLIECARD] = {"charliecard", "CharlieCard\ndetected!"},
    [CARD_TYPE_SMARTRIDER] = {"smartrider", "SmartRider\ndetected!"},
    [CARD_TYPE_TROIKA] = {"troika", "Troika\ndetected!"},
    [CARD_TYPE_GOCARD] = {"gocard", "Nextfare\ncard detected!"},
    [CARD_TYPE_OVC] = {"ovc", "OV-chipkaart\ndetected!"},
    [CARD_TYPE_TWO_CITIES] = {"two_cities", "Two Cities\ndetected!"},
    [CARD_TYPE_RENFE_SUM10] = {"renfe_sum10", "RENFE Suma 10\ndetected!"},
    [CARD_TYPE_RENFE_REGULAR] = {"renfe_regular", "RENFE Regular\ndetected!"},
    [CARD_TYPE_SANTO_DOMINGO] = {"santo_domingo", "Santo Domingo\ndetected!"},
    [CARD_TYPE_UNKNOWN] = {"Unknown Card", "MIFARE Classic\nUnknown card"},
    [CARD_TYPE_KEYS_NEEDED] = {"Unknown Card", "MIFARE Classic\nKeys needed"},
};

const char* card_type_get_plugin_name(CardType card_type) {
    return card_types[card_type].plugin;
}

const char* card_type_get_popup_text(CardType card_type) {
    return card_types[card_type].popup_text;
}

CardType determine_card_type(Nfc* nfc, MfClassicData* mfc_data, bool data_loaded) {
    // Check simple key-based cards first
    for(size_t i = 0; i < COUNT_OF(simple_checks); i++) {
        if(verify_mfc_key(
               nfc,
               mfc_data,
               data_loaded,
               simple_checks[i].key,
               simple_checks[i].sector,
               simple_checks[i].block_offset)) {
            return simple_checks[i].type;
        }
    }

    if(two_cities_verify(nfc, mfc_data, data_loaded)) return CARD_TYPE_TWO_CITIES;
    if(troika_verify(nfc, mfc_data, data_loaded)) return CARD_TYPE_TROIKA;
    for(size_t i = 0; i < COUNT_OF(signatures) && mfc_data; i++) {
        const uint8_t* data = &mfc_data->block[1].data[signatures[i].offset];
        if(memcmp(data, signatures[i].bytes, signatures[i].size) == 0) return signatures[i].type;
    }
    if(santo_domingo_verify(nfc, mfc_data, data_loaded)) return CARD_TYPE_SANTO_DOMINGO;

    // Live, the keys of the Suma 10 are only tried on cards of RENFE
    bool renfe = verify_mfc_key(nfc, mfc_data, data_loaded, RENFE_SECTOR_2_KEY, 2, 0);
    if((renfe || data_loaded) && renfe_suma10_verify(nfc, mfc_data, data_loaded)) {
        return CARD_TYPE_RENFE_SUM10;
    }
    if(renfe || renfe_regular_verify(mfc_data)) return CARD_TYPE_RENFE_REGULAR;

    return CARD_TYPE_UNKNOWN;
}

CardType read_card_with_known_keys(Metroflip* app) {
    Iso14443_3aData card;
    if(iso14443_3a_poller_sync_read(app->nfc, &card) != Iso14443_3aErrorNone) {
        return CARD_TYPE_LOST;
    }
    if(!mf_classic_key_cache_load(app->mfc_key_cache, card.uid, card.uid_len)) {
        return CARD_TYPE_KEYS_NEEDED;
    }

    // Some sectors may be missing: the plugins only show the ones that are there
    CardType card_type = CARD_TYPE_KEYS_NEEDED;
    MfClassicData* data = mf_classic_alloc();
    if(mf_classic_poller_sync_read(
           app->nfc, mf_classic_key_cache_get_keys(app->mfc_key_cache), data) !=
       MfClassicErrorNotPresent) {
        card_type = determine_card_type(NULL, data, true);
    }
    nfc_device_set_data(app->nfc_device, NfcProtocolMfClassic, data);
    mf_classic_free(data);
    return card_type;
}
