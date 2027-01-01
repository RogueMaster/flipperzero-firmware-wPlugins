#include "tagmyspool_card.h"
#include "tagmyspool_memory.h"

#include <furi.h>
#include <nfc/protocols/iso14443_3a/iso14443_3a.h>
#include <nfc/protocols/iso14443_3a/iso14443_3a_poller_sync.h>
#include <nfc/protocols/mf_classic/mf_classic_poller_sync.h>

#define TAG "TagMySpool"

#define TMS_DETECT_TYPE_ATTEMPTS 3

#define SW_OK              0x9000
#define SW_FAILED          0x6300
#define SW_WRONG_LENGTH    0x6700
#define SW_NOT_AUTHORIZED  0x6982
#define SW_WRONG_PARAMS    0x6A86
#define SW_INS_UNSUPPORTED 0x6D00
#define SW_CLA_UNSUPPORTED 0x6E00

TmsCard* tms_card_alloc(void) {
    TmsCard* card = malloc(sizeof(TmsCard));
    card->nfc = nfc_alloc();
    tms_card_reset(card);
    return card;
}

void tms_card_free(TmsCard* card) {
    furi_check(card);
    tms_card_reset(card);
    nfc_free(card->nfc);
    free(card);
}

void tms_card_reset(TmsCard* card) {
    furi_check(card);
    Nfc* nfc = card->nfc;
    memset(card, 0, sizeof(TmsCard));
    card->nfc = nfc;
}

TmsCardResult tms_card_detect(TmsCard* card) {
    furi_check(card);
    tms_card_reset(card);

    Iso14443_3aData* data = iso14443_3a_alloc();
    const Iso14443_3aError error = iso14443_3a_poller_sync_read(card->nfc, data);
    uint8_t sak = 0;
    if(error == Iso14443_3aErrorNone) {
        size_t uid_len = 0;
        const uint8_t* uid = iso14443_3a_get_uid(data, &uid_len);
        card->uid_len = MIN(uid_len, (size_t)TMS_UID_MAX);
        memcpy(card->uid, uid, card->uid_len);
        sak = iso14443_3a_get_sak(data);
    }
    iso14443_3a_free(data);

    if(error != Iso14443_3aErrorNone) {
        if(!tms_iso15693_inventory(card->nfc, card->uid)) return TmsCardResultAbsent;
        card->uid_len = TMS_ISO15693_UID;
        card->kind = TmsTagIso15693;
        card->present = true;
        return TmsCardResultOk;
    }

    if(sak == 0x00) {
        card->kind = TmsTagUltralight;
        card->present = true;
        return TmsCardResultOk;
    }

    for(size_t i = 0; i < TMS_DETECT_TYPE_ATTEMPTS; i++) {
        if(mf_classic_poller_sync_detect_type(card->nfc, &card->type) == MfClassicErrorNone) {
            card->kind = TmsTagMifareClassic;
            card->present = true;
            return TmsCardResultOk;
        }
    }

    return TmsCardResultUnsupported;
}

static size_t tms_put_sw(uint8_t* response, size_t offset, uint16_t sw) {
    response[offset] = sw >> 8;
    response[offset + 1] = sw & 0xFF;
    return offset + 2;
}

static uint16_t tms_card_load_key(TmsCard* card, const uint8_t* apdu, size_t len) {
    if(len != 5 + sizeof(MfClassicKey) || apdu[4] != sizeof(MfClassicKey)) return SW_WRONG_LENGTH;
    const uint8_t slot = apdu[3];
    if(slot >= TMS_KEY_SLOTS) return SW_WRONG_PARAMS;

    memcpy(card->keys[slot].data, &apdu[5], sizeof(MfClassicKey));
    card->key_loaded[slot] = true;
    return SW_OK;
}

static uint16_t tms_card_auth(TmsCard* card, const uint8_t* apdu, size_t len) {
    // FF 86 00 00 05 | version 01, 00, block, key type (60 = A, 61 = B), key slot
    if(len != 10 || apdu[4] != 5) return SW_WRONG_LENGTH;
    const uint8_t block = apdu[7];
    const uint8_t key_type = apdu[8];
    const uint8_t slot = apdu[9];

    card->authenticated = false;

    if(slot >= TMS_KEY_SLOTS || !card->key_loaded[slot]) return SW_WRONG_PARAMS;
    if(key_type != 0x60 && key_type != 0x61) return SW_WRONG_PARAMS;
    if(block >= mf_classic_get_total_block_num(card->type)) return SW_WRONG_PARAMS;

    card->auth_key = card->keys[slot];
    card->auth_key_type = key_type == 0x60 ? MfClassicKeyTypeA : MfClassicKeyTypeB;

    const MfClassicError error =
        mf_classic_poller_sync_auth(card->nfc, block, &card->auth_key, card->auth_key_type, NULL);
    if(error != MfClassicErrorNone) {
        FURI_LOG_D(TAG, "Auth block %u failed: %d", block, error);
        return SW_FAILED;
    }

    card->auth_sector = mf_classic_get_sector_by_block(block);
    card->authenticated = true;
    return SW_OK;
}

/** Every sync call selects the tag and authenticates again, so the key must outlive the auth APDU. */
static bool tms_card_can_access(const TmsCard* card, uint8_t block) {
    return card->authenticated && block < mf_classic_get_total_block_num(card->type) &&
           mf_classic_get_sector_by_block(block) == card->auth_sector;
}

static size_t tms_card_read(TmsCard* card, const uint8_t* apdu, size_t len, uint8_t* response) {
    if(len != 5 || apdu[4] != MF_CLASSIC_BLOCK_SIZE)
        return tms_put_sw(response, 0, SW_WRONG_LENGTH);
    const uint8_t block_num = apdu[3];
    if(!tms_card_can_access(card, block_num)) return tms_put_sw(response, 0, SW_NOT_AUTHORIZED);

    MfClassicBlock block = {};
    const MfClassicError error = mf_classic_poller_sync_read_block(
        card->nfc, block_num, &card->auth_key, card->auth_key_type, &block);
    if(error != MfClassicErrorNone) {
        FURI_LOG_D(TAG, "Read block %u failed: %d", block_num, error);
        return tms_put_sw(response, 0, SW_FAILED);
    }

    memcpy(response, block.data, MF_CLASSIC_BLOCK_SIZE);
    return tms_put_sw(response, MF_CLASSIC_BLOCK_SIZE, SW_OK);
}

static uint16_t tms_card_write(TmsCard* card, const uint8_t* apdu, size_t len) {
    if(len != 5 + MF_CLASSIC_BLOCK_SIZE || apdu[4] != MF_CLASSIC_BLOCK_SIZE) {
        return SW_WRONG_LENGTH;
    }
    const uint8_t block_num = apdu[3];
    if(!tms_card_can_access(card, block_num)) return SW_NOT_AUTHORIZED;

    MfClassicBlock block;
    memcpy(block.data, &apdu[5], MF_CLASSIC_BLOCK_SIZE);
    const MfClassicError error = mf_classic_poller_sync_write_block(
        card->nfc, block_num, &card->auth_key, card->auth_key_type, &block);
    if(error != MfClassicErrorNone) {
        FURI_LOG_D(TAG, "Write block %u failed: %d", block_num, error);
        return SW_FAILED;
    }

    return SW_OK;
}

static bool tms_memory_params_valid(const uint8_t* apdu, size_t size) {
    return apdu[2] == 0 && size > 0 && size <= TMS_UNIT_SIZE * TMS_UNITS_MAX &&
           size % TMS_UNIT_SIZE == 0;
}

static size_t tms_memory_read(TmsCard* card, const uint8_t* apdu, size_t len, uint8_t* response) {
    const size_t size = apdu[4];
    if(len != 5 || !tms_memory_params_valid(apdu, size)) {
        return tms_put_sw(response, 0, SW_WRONG_LENGTH);
    }

    uint8_t data[TMS_UNIT_SIZE * TMS_UNITS_MAX];
    const bool ok = card->kind == TmsTagUltralight ?
                        tms_ultralight_read(card->nfc, apdu[3], data) :
                        tms_iso15693_read(card->nfc, apdu[3], size / TMS_UNIT_SIZE, data);
    if(!ok) return tms_put_sw(response, 0, SW_FAILED);
    memcpy(response, data, size);
    return tms_put_sw(response, size, SW_OK);
}

static uint16_t tms_memory_write(TmsCard* card, const uint8_t* apdu, size_t len) {
    const size_t size = apdu[4];
    if(len != 5 + size || !tms_memory_params_valid(apdu, size)) return SW_WRONG_LENGTH;

    const size_t count = size / TMS_UNIT_SIZE;
    const bool ok = card->kind == TmsTagUltralight ?
                        tms_ultralight_write(card->nfc, apdu[3], count, &apdu[5]) :
                        tms_iso15693_write(card->nfc, apdu[3], count, &apdu[5]);
    return ok ? SW_OK : SW_FAILED;
}

static size_t
    tms_memory_command(TmsCard* card, const uint8_t* apdu, size_t len, uint8_t* response) {
    const size_t size = apdu[4];
    uint8_t request[TMS_ISO15693_RX_MAX];
    if(card->kind != TmsTagIso15693) return tms_put_sw(response, 0, SW_INS_UNSUPPORTED);
    if(size == 0 || len != 5 + size || size + 1 > sizeof(request)) {
        return tms_put_sw(response, 0, SW_WRONG_LENGTH);
    }

    // Flags 0 let the reader choose: one subcarrier, high data rate, no address.
    request[0] = apdu[3] ? apdu[3] : 0x02;
    memcpy(&request[1], &apdu[5], size);
    const size_t response_len = tms_iso15693_command(card->nfc, request, size + 1, response);
    return tms_put_sw(response, response_len, response_len ? SW_OK : SW_FAILED);
}

size_t tms_card_apdu(TmsCard* card, const uint8_t* apdu, size_t apdu_len, uint8_t* response) {
    furi_check(card);
    furi_check(apdu);
    furi_check(response);

    if(apdu_len < 5) return tms_put_sw(response, 0, SW_WRONG_LENGTH);
    if(apdu[0] != 0xFF) return tms_put_sw(response, 0, SW_CLA_UNSUPPORTED);
    if(!card->present) return tms_put_sw(response, 0, SW_FAILED);

    if(apdu[1] == 0xCA) {
        memcpy(response, card->uid, card->uid_len);
        return tms_put_sw(response, card->uid_len, SW_OK);
    }

    if(card->kind != TmsTagMifareClassic) {
        switch(apdu[1]) {
        case 0xB0:
            return tms_memory_read(card, apdu, apdu_len, response);
        case 0xD6:
            return tms_put_sw(response, 0, tms_memory_write(card, apdu, apdu_len));
        case 0xFB:
            return tms_memory_command(card, apdu, apdu_len, response);
        default:
            return tms_put_sw(response, 0, SW_INS_UNSUPPORTED);
        }
    }

    switch(apdu[1]) {
    case 0x82:
        return tms_put_sw(response, 0, tms_card_load_key(card, apdu, apdu_len));
    case 0x86:
        return tms_put_sw(response, 0, tms_card_auth(card, apdu, apdu_len));
    case 0xB0:
        return tms_card_read(card, apdu, apdu_len, response);
    case 0xD6:
        return tms_put_sw(response, 0, tms_card_write(card, apdu, apdu_len));
    default:
        return tms_put_sw(response, 0, SW_INS_UNSUPPORTED);
    }
}
