#include "../metroflip_i.h"
#include "keys.h"
#include <bit_lib.h>
#include <nfc/protocols/mf_classic/mf_classic.h>
#include <nfc/protocols/mf_classic/mf_classic_poller.h>
#include <nfc/nfc.h>
#include <nfc/protocols/mf_classic/mf_classic_poller_sync.h>
#include <nfc/protocols/iso14443_3a/iso14443_3a_poller_sync.h>
#include "../api/metroflip/metroflip_api.h"
#include <storage/storage.h>
#include <string.h>

#define TAG "keys_check"

// The card was moved while the keys were tried: one that did not work may be the right one
static bool is_card_lost;

static bool try_key(Nfc* nfc, uint8_t block, uint64_t number, MfClassicKeyType type) {
    if(is_card_lost) return false; // the other keys would only take time

    MfClassicKey key = {0};
    bit_lib_num_to_bytes_be(number, COUNT_OF(key.data), key.data);
    MfClassicAuthContext auth_ctx;
    MfClassicError error = mf_classic_poller_sync_auth(nfc, block, &key, type, &auth_ctx);
    if(error != MfClassicErrorNone) {
        // Once more: a card that just missed something is as silent as one with another key
        error = mf_classic_poller_sync_auth(nfc, block, &key, type, &auth_ctx);
    }
    if(error == MfClassicErrorNotPresent) is_card_lost = true;
    return error == MfClassicErrorNone;
}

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
        return try_key(nfc, block, expected_key, MfClassicKeyTypeA);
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

// These are the last ones, so that nobody else has to wait for them
static const SimpleCardCheck last_checks[] = {
    {CARD_TYPE_MOSCOW_SOCIAL, 0x2735FC181807, 1, 0},
    {CARD_TYPE_KAZAN, 0xE954024EE754, 8, 0},
    {CARD_TYPE_KAZAN_2, 0x2058EAEE8446, 8, 0},
    {CARD_TYPE_SZPPK, 0x2EA9493CAA7C, 19, 0},
    {CARD_TYPE_SEVPPK, 0x9AC9A9B5E809, 19, 0},
    {CARD_TYPE_SKPPK, 0xE9E3265B45B1, 19, 0},
};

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
    {CARD_TYPE_GAUTRAIN, 0, 11, {0xB1, 0x80, 0, 0, 0x06, 0xB5, 0x5C, 0, 0x13, 0xAE, 0xE4}},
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
        return try_key(nfc, block, santo_domingo_sector0_key_b, MfClassicKeyTypeB);
    }

    if(!mfc_data) return false;
    if(!mf_classic_is_block_read(mfc_data, 1) || !mf_classic_is_block_read(mfc_data, 2)) {
        return false;
    }

    static const uint8_t sig_b1[] = {
        0x35, 0x80, 0x00, 0x00, 0x04, 0xD0, 0xFC, 0x40, 0x10, 0x06, 0x84, 0x03};
    static const uint8_t sig_b2[] = {0x34, 0x3F, 0x10, 0x00};
    const uint8_t* b1 = mfc_data->block[1].data;

    /* Bytes 12-13 of block 1 are card specific, the rest is fixed. */
    return memcmp(b1, sig_b1, sizeof(sig_b1)) == 0 && b1[14] == 0x43 && b1[15] == 0xF1 &&
           memcmp(mfc_data->block[2].data, sig_b2, sizeof(sig_b2)) == 0;
}

// All RENFE cards seen so far have this key A in sector 2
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
    const char* keys; // the file with the keys, if it has not the name of the plugin
} card_types[] = {
    [CARD_TYPE_BIP] = {"bip", "Bip!\ndetected!"},
    [CARD_TYPE_METROMONEY] = {"metromoney", "MetroMoney\ndetected!"},
    [CARD_TYPE_CHARLIECARD] = {"charliecard", "CharlieCard\ndetected!"},
    [CARD_TYPE_SMARTRIDER] = {"smartrider", "SmartRider\ndetected!"},
    [CARD_TYPE_TROIKA] = {"troika", "Troika\ndetected!"},
    [CARD_TYPE_GOCARD] = {"gocard", "Nextfare\ncard detected!"},
    [CARD_TYPE_OVC] = {"ovc", "OV-chipkaart\ndetected!"},
    [CARD_TYPE_GAUTRAIN] = {"ovc", "Gautrain card\ndetected!"},
    [CARD_TYPE_PODOROZHNIK] = {"podorozhnik", "Podorozhnik\ndetected!"},
    [CARD_TYPE_TWO_CITIES] = {"two_cities", "Two Cities\ndetected!"},
    [CARD_TYPE_RENFE_SUM10] = {"renfe_sum10", "RENFE Suma 10\ndetected!"},
    [CARD_TYPE_RENFE_REGULAR] = {"renfe_regular", "RENFE Regular\ndetected!"},
    [CARD_TYPE_SANTO_DOMINGO] = {"santo_domingo", "Santo Domingo\ndetected!"},
    [CARD_TYPE_MOSCOW_SOCIAL] = {"classic", "Moscow Social\ncard detected!", "moscow_social"},
    [CARD_TYPE_KAZAN] = {"classic", "Kazan card\ndetected!", "kazan"},
    [CARD_TYPE_KAZAN_2] = {"classic", "Kazan card\ndetected!", "kazan_2"},
    [CARD_TYPE_SZPPK] = {"classic", "SZPPK card\ndetected!", "szppk"},
    [CARD_TYPE_SEVPPK] = {"classic", "SevPPK card\ndetected!", "sevppk"},
    [CARD_TYPE_SKPPK] = {"classic", "SKPPK card\ndetected!", "skppk"},
    // This plugin has all the cards that can only be told apart by their data
    [CARD_TYPE_UNKNOWN] = {"classic", "MIFARE Classic\nUnknown card"},
};

const char* card_type_get_plugin_name(CardType card_type) {
    return card_types[card_type].plugin;
}

const char* card_type_get_popup_text(CardType card_type) {
    return card_types[card_type].popup_text;
}

static CardType check_keys(
    Nfc* nfc,
    MfClassicData* mfc_data,
    bool data_loaded,
    const SimpleCardCheck* checks,
    size_t count) {
    for(size_t i = 0; i < count; i++) {
        if(verify_mfc_key(
               nfc,
               mfc_data,
               data_loaded,
               checks[i].key,
               checks[i].sector,
               checks[i].block_offset)) {
            return checks[i].type;
        }
    }
    return CARD_TYPE_UNKNOWN;
}

CardType determine_card_type(Nfc* nfc, MfClassicData* mfc_data, bool data_loaded) {
    // Check simple key-based cards first
    CardType type = check_keys(nfc, mfc_data, data_loaded, simple_checks, COUNT_OF(simple_checks));
    if(type != CARD_TYPE_UNKNOWN) return type;

    // A Podorozhnik, or with the second key a Troika as well: the card called Two Cities
    if(verify_mfc_key(nfc, mfc_data, data_loaded, 0xe56ac127dd45, 4, 0)) {
        return verify_mfc_key(nfc, mfc_data, data_loaded, 0x2aa05ed1856f, 2, 0) ?
                   CARD_TYPE_TWO_CITIES :
                   CARD_TYPE_PODOROZHNIK;
    }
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

    return check_keys(nfc, mfc_data, data_loaded, last_checks, COUNT_OF(last_checks));
}

// Adds the keys of such a file, the NFC app writes one for each card that is saved there
static bool load_keys(const char* path, MfClassicDeviceKeys* keys) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    FlipperFormat* file = flipper_format_buffered_file_alloc(storage);

    uint64_t map_a, map_b;
    bool loaded = flipper_format_buffered_file_open_existing(file, path) &&
                  flipper_format_read_hex_uint64(file, "Key A map", &map_a, 1) &&
                  flipper_format_read_hex_uint64(file, "Key B map", &map_b, 1);
    for(uint8_t i = 0; i < 2 * MF_CLASSIC_TOTAL_SECTORS_MAX && loaded; i++) {
        uint8_t sector = i / 2;
        bool b = i % 2;
        if(!FURI_BIT(b ? map_b : map_a, sector)) continue;

        char name[16];
        snprintf(name, sizeof(name), "Key %c sector %u", b ? 'B' : 'A', sector);
        MfClassicKey key;
        loaded = flipper_format_read_hex(file, name, key.data, sizeof(key.data));
        if(loaded && b) {
            keys->key_b[sector] = key;
            FURI_BIT_SET(keys->key_b_mask, sector);
        } else if(loaded) {
            keys->key_a[sector] = key;
            FURI_BIT_SET(keys->key_a_mask, sector);
        }
    }

    flipper_format_free(file);
    furi_record_close(RECORD_STORAGE);
    return loaded;
}

// Used while the firmware reads a card
struct ClassicReader {
    MfClassicDeviceKeys keys;
    uint8_t sector;
    uint8_t type; // of the next key for it: A, B, or both have been used
    uint8_t tries;
    bool is_lost; // the card was moved during this sector
    bool is_away; // it is not back yet
    uint8_t ticks_away;
    uint8_t uid[ISO14443_3A_MAX_UID_SIZE];
    uint8_t uid_len;
    bool has_common_keys;
    bool is_cached;
    char cache_path[48];
    char copy_path[48];
};

/* The firmware asks for one of the last blocks to tell the size of a card. One that has missed the
 * question is too small then, and one with 2 KB has 1 KB. So look at what the card says itself, and
 * whether there was something behind the last sector. There is no type for 2 KB, that becomes 4 KB */
static MfClassicType get_real_type(const MfClassicData* data) {
    MfClassicType type = data->type;
    uint8_t sak = data->iso14443_3a_data->sak;
    if(type == MfClassicTypeMini && sak != 0x09) type = MfClassicType1k;
    if(type == MfClassicType1k && (sak == 0x18 || sak == 0x38)) type = MfClassicType4k;
    while((data->key_a_mask | data->key_b_mask) >> mf_classic_get_total_sectors_num(type))
        type++;
    return type;
}

static bool classic_reader_has_key(const ClassicReader* reader, MfClassicKeyType type) {
    uint64_t mask = type == MfClassicKeyTypeA ? reader->keys.key_a_mask : reader->keys.key_b_mask;
    return FURI_BIT(mask, reader->sector);
}

// Has everything been read with the keys for this sector?
static bool classic_reader_is_complete(const ClassicReader* reader, const MfClassicData* data) {
    for(uint8_t type = MfClassicKeyTypeA; type <= MfClassicKeyTypeB; type++) {
        if(classic_reader_has_key(reader, type) &&
           !mf_classic_is_key_found(data, reader->sector, type)) {
            return false;
        }
    }

    uint8_t first_block = mf_classic_get_first_block_num_of_sector(reader->sector);
    for(uint8_t i = 0; i < mf_classic_get_blocks_num_in_sector(reader->sector); i++) {
        if(!mf_classic_is_block_read(data, first_block + i)) return false;
    }
    return true;
}

// Goes on to the next key that is known. Returns false after the last one
static bool classic_reader_next(ClassicReader* reader, const MfClassicData* data) {
    while(reader->sector < MF_CLASSIC_TOTAL_SECTORS_MAX) {
        if(reader->type <= MfClassicKeyTypeB) {
            if(classic_reader_has_key(reader, reader->type++)) return true;
            continue;
        }

        if(classic_reader_has_key(reader, MfClassicKeyTypeA) ||
           classic_reader_has_key(reader, MfClassicKeyTypeB)) {
            /* The firmware leaves out the blocks that it could not read, and goes on after the card
             * was away. So do the same sector again. Not for ever, it may be the fault of the card */
            const uint8_t max_tries = reader->is_lost ? 10 : 2;
            reader->type = MfClassicKeyTypeA;
            if(++reader->tries < max_tries && !classic_reader_is_complete(reader, data)) continue;

            if(reader->sector >= mf_classic_get_total_sectors_num(get_real_type(data))) {
                return false;
            }
        }
        reader->sector++;
        reader->type = MfClassicKeyTypeA;
        reader->tries = 0;
        reader->is_lost = false;
    }
    return false;
}

// The firmware goes on with any card of this kind, which may not be the one that was moved away
static bool classic_reader_is_other_card(const ClassicReader* reader, const MfClassicData* data) {
    const Iso14443_3aData* card = data->iso14443_3a_data;
    if(!card->uid_len) return false; // there was none yet
    if(card->uid_len == 4 && card->uid[0] == 0x08) return false; // a random one, new each time
    return card->uid_len != reader->uid_len || memcmp(card->uid, reader->uid, card->uid_len) != 0;
}

static NfcCommand classic_reader_callback(NfcGenericEvent event, void* context) {
    furi_assert(event.protocol == NfcProtocolMfClassic);

    Metroflip* app = context;
    ClassicReader* reader = app->classic_reader;
    const MfClassicPollerEvent* mfc_event = event.event_data;
    NfcCommand command = NfcCommandContinue;

    if(mfc_event->type == MfClassicPollerEventTypeRequestMode) {
        mfc_event->data->poller_mode.mode = MfClassicPollerModeRead;
        mfc_event->data->poller_mode.data = NULL;
    } else if(mfc_event->type == MfClassicPollerEventTypeRequestReadSector) {
        MfClassicPollerEventDataReadSectorRequest* request =
            &mfc_event->data->read_sector_request_data;
        const MfClassicData* data = nfc_poller_get_data(app->poller);
        request->key_provided = false;
        if(classic_reader_is_other_card(reader, data)) {
            view_dispatcher_send_custom_event(app->view_dispatcher, MetroflipCustomEventCardLost);
            return NfcCommandStop;
        }

        request->key_provided = classic_reader_next(reader, data);
        if(request->key_provided) {
            request->sector_num = reader->sector;
            request->key_type = reader->type - 1;
            request->key = request->key_type == MfClassicKeyTypeA ?
                               reader->keys.key_a[reader->sector] :
                               reader->keys.key_b[reader->sector];
        }
    } else if(mfc_event->type == MfClassicPollerEventTypeCardLost) {
        // The firmware waits for it and goes on
        reader->is_lost = true;
        reader->is_away = true;
        view_dispatcher_send_custom_event(app->view_dispatcher, MetroflipCustomEventPollerFail);
    } else if(mfc_event->type == MfClassicPollerEventTypeCardDetected) {
        reader->is_away = false;
        reader->ticks_away = 0;
        view_dispatcher_send_custom_event(app->view_dispatcher, MetroflipCustomEventCardDetected);
    } else if(mfc_event->type == MfClassicPollerEventTypeSuccess) {
        view_dispatcher_send_custom_event(app->view_dispatcher, MetroflipCustomEventPollerSuccess);
        command = NfcCommandStop;
    }

    return command;
}

bool classic_reader_start(Metroflip* app) {
    is_card_lost = false;
    app->mfc_card_type = determine_card_type(app->nfc, NULL, false);
    if(is_card_lost) return false;

    Iso14443_3aData card;
    if(iso14443_3a_poller_sync_read(app->nfc, &card) != Iso14443_3aErrorNone) return false;

    ClassicReader* reader = malloc(sizeof(ClassicReader));
    reader->has_common_keys = app->mfc_card_type <= CARD_TYPE_LAST_WITH_KEYS;
    if(reader->has_common_keys) {
        // The Troika cards with 4 KB have different ones
        MfClassicType type = MfClassicType1k;
        if(app->mfc_card_type == CARD_TYPE_TROIKA) {
            mf_classic_poller_sync_detect_type(app->nfc, &type);
            if(card.sak & 0x10) type = MfClassicType4k; // it says so itself, even if it was moved
        }
        snprintf(
            reader->cache_path,
            sizeof(reader->cache_path),
            APP_ASSETS_PATH("keys/%s%s.keys"),
            card_types[app->mfc_card_type].keys ? card_types[app->mfc_card_type].keys :
                                                  card_type_get_plugin_name(app->mfc_card_type),
            type == MfClassicType4k ? "_4k" : "");
        load_keys(reader->cache_path, &reader->keys);
    }

    // The ones that the NFC app has found on this card. The copy is still there after the cache of
    // the NFC app has been deleted
    char uid[2 * ISO14443_3A_MAX_UID_SIZE + 1];
    uid_to_string(card.uid, card.uid_len, uid, sizeof(uid));
    snprintf(reader->cache_path, sizeof(reader->cache_path), "/ext/nfc/.cache/%s.keys", uid);
    snprintf(reader->copy_path, sizeof(reader->copy_path), "/ext/nfc/assets/.%s.keys", uid);
    reader->is_cached = load_keys(reader->cache_path, &reader->keys);
    if(!reader->is_cached) load_keys(reader->copy_path, &reader->keys);

    memcpy(reader->uid, card.uid, card.uid_len);
    reader->uid_len = card.uid_len;

    // It may be gone already. The firmware only says so about a card that it has seen before
    reader->is_away = true;

    app->classic_reader = reader;
    app->poller = nfc_poller_alloc(app->nfc, NfcProtocolMfClassic);
    nfc_poller_start(app->poller, classic_reader_callback, app);
    return true;
}

bool classic_reader_is_card_gone(Metroflip* app) {
    // There are four ticks in a second. After three of them it is time to look for any other card
    ClassicReader* reader = app->classic_reader;
    reader->ticks_away = reader->is_away ? reader->ticks_away + 1 : 0;
    return reader->ticks_away == 12;
}

void classic_reader_finish(Metroflip* app) {
    ClassicReader* reader = app->classic_reader;

    // The poller has been stopped and does not need it any more
    MfClassicData* data = (MfClassicData*)nfc_poller_get_data(app->poller);
    data->type = get_real_type(data);
    app->keys_needed = !data->key_a_mask && !data->key_b_mask;

    if(!app->keys_needed && !reader->has_common_keys) {
        // Now there is more to tell the type than the few keys that were tried before
        CardType card_type = determine_card_type(NULL, data, true);
        if(card_type != CARD_TYPE_UNKNOWN) app->mfc_card_type = card_type;

        if(reader->is_cached && app->mfc_card_type != CARD_TYPE_UNKNOWN) {
            Storage* storage = furi_record_open(RECORD_STORAGE);
            storage_simply_remove(storage, reader->copy_path);
            storage_common_copy(storage, reader->cache_path, reader->copy_path);
            furi_record_close(RECORD_STORAGE);
        }
    }
    nfc_device_set_data(app->nfc_device, NfcProtocolMfClassic, data);
    app->card_type = card_type_get_plugin_name(app->mfc_card_type);
}

void classic_reader_free(Metroflip* app) {
    free(app->classic_reader);
    app->classic_reader = NULL;
}
