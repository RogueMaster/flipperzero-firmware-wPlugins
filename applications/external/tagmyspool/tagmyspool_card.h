/**
 * Tag access behind the PC/SC storage-card pseudo-APDUs.
 *
 *   FF CA            UID
 *   FF 82, FF 86     load key, authenticate (MIFARE Classic)
 *   FF B0, FF D6     read, write: 16-byte blocks on MIFARE Classic, up to four
 *                    4-byte pages or blocks on NTAG / Ultralight and ISO 15693
 *   FF FB 00 <flags> any other ISO 15693 command, as on ACS readers
 */
#pragma once

#include <nfc/nfc.h>
#include <nfc/protocols/mf_classic/mf_classic.h>

#define TMS_KEY_SLOTS    2
#define TMS_UID_MAX      10
#define TMS_APDU_RSP_MAX (MF_CLASSIC_BLOCK_SIZE + 2)

typedef enum {
    TmsTagMifareClassic = 0,
    TmsTagUltralight = 1,
    TmsTagIso15693 = 2,
} TmsTagKind;

typedef enum {
    TmsCardResultOk,
    TmsCardResultAbsent,
    TmsCardResultUnsupported,
} TmsCardResult;

typedef struct {
    Nfc* nfc;

    bool present;
    TmsTagKind kind;
    MfClassicType type;
    uint8_t uid[TMS_UID_MAX];
    size_t uid_len;

    MfClassicKey keys[TMS_KEY_SLOTS];
    bool key_loaded[TMS_KEY_SLOTS];

    bool authenticated;
    uint8_t auth_sector;
    MfClassicKey auth_key;
    MfClassicKeyType auth_key_type;
} TmsCard;

TmsCard* tms_card_alloc(void);

void tms_card_free(TmsCard* card);

/** Forget the current tag along with every key the phone loaded. */
void tms_card_reset(TmsCard* card);

/** Look for a tag once. Does not wait. */
TmsCardResult tms_card_detect(TmsCard* card);

/**
 * Run one pseudo-APDU against the detected tag.
 * @param response at least TMS_APDU_RSP_MAX bytes
 * @return response length, status word included
 */
size_t tms_card_apdu(TmsCard* card, const uint8_t* apdu, size_t apdu_len, uint8_t* response);
