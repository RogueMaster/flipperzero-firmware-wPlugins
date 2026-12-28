#include "wmbus_tpl_crypto.h"
#include "wmbus_aes.h"

#include <string.h>

/* Mode 5: IV = M(2) A(6) AccessNo x 8. M and A come from the TPL long
 * header (ID4 M2 Ver Type) when there is one, else from the link header. */
static bool decrypt_mode5(
    const WmbusLinkFrame* link,
    const uint8_t key[16],
    const uint8_t* ct,
    size_t ct_len,
    uint8_t* out) {
    WmbusCryptoIvCtx ivx = {.m_field = link->M, .access_no = (uint8_t)link->access_no};
    if(link->tpl_long) {
        ivx.m_field = (uint16_t)(link->apdu[4] | (link->apdu[5] << 8));
        memcpy(ivx.a_field, link->apdu, 4);
        ivx.a_field[4] = link->apdu[6];
        ivx.a_field[5] = link->apdu[7];
    } else {
        ivx.a_field[0] = (uint8_t)(link->id);
        ivx.a_field[1] = (uint8_t)(link->id >> 8);
        ivx.a_field[2] = (uint8_t)(link->id >> 16);
        ivx.a_field[3] = (uint8_t)(link->id >> 24);
        ivx.a_field[4] = link->version;
        ivx.a_field[5] = link->medium;
    }
    uint8_t iv[16];
    wmbus_aes_build_iv5(&ivx, iv);
    return wmbus_aes_cbc_decrypt(key, iv, ct, ct_len, out);
}

/* Mode 7 (OMS Vol.2 v4, wmbusmeters `decrypt_TPL_AES_CBC_NO_IV`):
 * Kenc = CMAC(key, 00 || AFL counter || meter ID || 07 x 7), where the
 * meter ID is the TPL long-header ID if there is one, else the link ID;
 * then AES-CBC with a zero IV.
 *
 * The AFL MAC is not checked: the 2F 2F filler already tells a wrong key
 * from a right one, and the app only displays what it receives. */
static bool decrypt_mode7(
    const WmbusLinkFrame* link,
    const uint8_t key[16],
    const uint8_t* ct,
    size_t ct_len,
    uint8_t* out) {
    if(link->tpl_kdf_sel != 1 || !link->has_afl || !link->afl_has_counter) return false;
    uint8_t id[4];
    if(link->tpl_long) {
        memcpy(id, link->apdu, 4);
    } else {
        id[0] = (uint8_t)(link->id);
        id[1] = (uint8_t)(link->id >> 8);
        id[2] = (uint8_t)(link->id >> 16);
        id[3] = (uint8_t)(link->id >> 24);
    }
    uint8_t kenc[16];
    wmbus_aes_kdf_oms(key, WMBUS_KDF_KENC_FROM_METER, link->afl_counter, id, kenc);
    uint8_t iv[16] = {0};
    bool ok = wmbus_aes_cbc_decrypt(kenc, iv, ct, ct_len, out);
    memset(kenc, 0, sizeof(kenc));
    return ok;
}

/* Sanxing S34U28 (KPL,01,02) puts 60 9B where the 2F 2F filler belongs
 * (wmbusmeters wmbus.cc, buggy_sanxing_609B; issue #2042). Only its mode 5,
 * short header telegrams are read this way. */
static bool is_sanxing(const WmbusLinkFrame* link) {
    return (link->M & 0x7FFF) == 0x2E0C /* KPL */ && link->version == 0x01 &&
           link->medium == 0x02 && link->enc_mode == 5 && !link->tpl_long;
}

/* The key check for it, in place of the usual one: 60 9B (or 2F 2F) first,
 * and the 2F 2F padding that ends the encrypted blocks. A wrong key gives
 * random bytes and passes with probability 2 x 2^-16 x 2^-16 = 2^-31 (the
 * usual check: 2^-16). That holds only if the last decrypted block is the
 * last one sent, so the caller rejects a cut frame. */
static bool sanxing_key_ok(const uint8_t* p, size_t n) {
    bool head = (p[0] == 0x60 && p[1] == 0x9B) || wmbus_aes_verify_2f2f(p, n);
    return head && p[n - 2] == 0x2F && p[n - 1] == 0x2F;
}

bool wmbus_tpl_decrypt(
    const WmbusLinkFrame* link,
    const uint8_t key[16],
    uint8_t* out,
    size_t cap,
    const uint8_t** plain,
    size_t* plain_len,
    size_t* enc_end) {
    if(!link || !key || !out || !plain || !plain_len) return false;
    if(link->enc_mode != 5 && link->enc_mode != 7) return false;
    size_t hdr = link->tpl_hdr_len;
    if(hdr == 0 || link->apdu_len <= hdr) return false;

    const uint8_t* ct = link->apdu + hdr;
    size_t avail = link->apdu_len - hdr;
    size_t ct_len = avail;
    if(link->tpl_enc_blocks && (size_t)link->tpl_enc_blocks * 16 < avail)
        ct_len = (size_t)link->tpl_enc_blocks * 16;
    ct_len &= ~(size_t)0x0F; /* whole 16-byte blocks only */
    if(ct_len < 16 || ct_len > cap) return false;
    bool sanxing = is_sanxing(link);
    if(sanxing) {
        /* All the blocks the CW counts, or whole blocks to the end. */
        size_t want = link->tpl_enc_blocks ? (size_t)link->tpl_enc_blocks * 16 : avail;
        if(ct_len != want) return false;
    }

    bool ok = (link->enc_mode == 5) ? decrypt_mode5(link, key, ct, ct_len, out) :
                                      decrypt_mode7(link, key, ct, ct_len, out);
    if(!ok) return false;
    if(!(sanxing ? sanxing_key_ok(out, ct_len) : wmbus_aes_verify_2f2f(out, ct_len))) return false;

    /* Bytes after the encrypted blocks (CW block count) are sent in the
     * clear; they belong to the same record stream. */
    size_t tail = avail - ct_len;
    if(tail > cap - ct_len) tail = cap - ct_len;
    memcpy(out + ct_len, ct + ct_len, tail);
    size_t total = ct_len + tail;
    *plain = out + 2; /* skip the 2F 2F filler (Sanxing: 60 9B) */
    *plain_len = total - 2;
    if(enc_end) *enc_end = ct_len - 2;
    return true;
}
