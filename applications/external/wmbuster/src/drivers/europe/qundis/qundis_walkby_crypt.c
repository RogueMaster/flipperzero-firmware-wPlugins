/* The encrypted Qundis walk-by block, a file of its own: whether a telegram is
 * encrypted is asked for every one heard, so this is in the app and the
 * decoder (qundis_walkby.c) in a driver pack.
 *
 * Byte 4 is 35 and bytes 5-52 are AES-128-CBC with the
 * meter key; decrypted, they are the layout in qundis_walkby.c. The IV is that
 * of mode 5, with byte 2 as the access number and the identity of the meter:
 * behind a radio converter that is the 07 79 record, not the link header
 * (wmbusmeters src/manufacturer_specificities.cc, tryDecodeQundisWalkByAes;
 * issues #2025 and #2100). */

#include "qundis_walkby.h"

#include "../../engine/oms_split.h"
#include "../../../protocol/wmbus_aes.h"

#include <string.h>

#define BLOCK_LEN QUNDIS_WALKBY_LEN
#define ENC_MARK  0x35 /* byte 4 of an encrypted block, 00 in clear */
#define ENC_AT    5
#define ENC_LEN   48
#define ENC_PAD   0x2F /* byte 52, in every public telegram */

#define MEDIUM_HCA       0x08
#define MEDIUM_CONVERTER 0x37

typedef struct {
    const uint8_t* block;
    const uint8_t* identity; /* ID(4) M(2) Ver Type */
} Find;

/* The two records, without the OMS walker, which is not in the app. */
static Find find(const uint8_t* a, size_t len) {
    static const uint8_t block_head[] = {0x0D, 0xFF, 0x5F, BLOCK_LEN};
    static const uint8_t identity_head[] = {0x07, 0x79};
    Find f = {NULL, NULL};
    for(size_t i = 0; i < len; i = oms_split_next(a, len, i)) {
        const uint8_t* p = a + i;
        size_t left = len - i;
        if(!f.block && left >= sizeof(block_head) + BLOCK_LEN &&
           !memcmp(p, block_head, sizeof(block_head)))
            f.block = p + sizeof(block_head);
        else if(
            !f.identity && left >= sizeof(identity_head) + 8 &&
            !memcmp(p, identity_head, sizeof(identity_head)))
            f.identity = p + sizeof(identity_head);
    }
    return f;
}

/* Warm, plain, hot and cold water. */
static bool is_water(uint8_t medium) {
    return medium == 0x06 || medium == 0x07 || medium == 0x15 || medium == 0x16;
}

/* The block's own type is encrypted. The medium, behind a radio converter
 * that of the 07 79 record, rules out water; qundis_walkby_header_known() checks the type
 * after the decryption. */
static bool encrypted(const Find* f, uint8_t medium) {
    const uint8_t* b = f->block;
    if(!b || b[0] != 0x00 || b[1] != 0x82 || b[4] != ENC_MARK) return false;
    if(b[3] == 0x00 || medium == MEDIUM_HCA) return true;
    if(f->identity) medium = f->identity[7];
    return b[3] == QUNDIS_WALKBY_B3_HEAT && !is_water(medium);
}

bool qundis_walkby_is_encrypted(const WmbusLinkFrame* link) {
    if(link->ci != 0x78) return false;
    Find f = find(link->apdu, link->apdu_len);
    return encrypted(&f, link->medium);
}

bool qundis_walkby_decrypt(
    const WmbusLinkFrame* link,
    const uint8_t key[16],
    uint8_t* out,
    size_t cap) {
    if(link->ci != 0x78 || link->apdu_len > cap) return false;
    Find f = find(link->apdu, link->apdu_len);
    if(!encrypted(&f, link->medium)) return false;

    WmbusCryptoIvCtx ivx = {.m_field = link->M, .access_no = f.block[2]};
    if(f.identity) {
        ivx.m_field = (uint16_t)(f.identity[4] | (f.identity[5] << 8));
        memcpy(ivx.a_field, f.identity, 4);
        memcpy(ivx.a_field + 4, f.identity + 6, 2);
    } else {
        /* The type byte of the IV only changes the low byte of the total,
         * which no check below can tell from a right one. */
        if(link->medium == MEDIUM_CONVERTER) return false;
        memcpy(ivx.a_field, link->a_raw, 6);
    }
    uint8_t iv[16];
    wmbus_aes_build_iv5(&ivx, iv);

    size_t at = (size_t)(f.block - link->apdu);
    memcpy(out, link->apdu, link->apdu_len);
    if(!wmbus_aes_cbc_decrypt(key, iv, f.block + ENC_AT, ENC_LEN, out + at + ENC_AT)) return false;
    out[at + 4] = 0x00;
    /* A wrong key gives random bytes: these four fit by chance once in 600
     * million telegrams, and readings also need their digits to be BCD. */
    return qundis_walkby_header_known(out + at) && out[at + BLOCK_LEN - 1] == ENC_PAD;
}
