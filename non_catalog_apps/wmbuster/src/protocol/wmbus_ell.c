#include "wmbus_ell.h"
#include "wmbus_aes.h"
#include "wmbus_crc.h"

#include <string.h>

bool wmbus_ell_unwrap(
    const WmbusLinkFrame* link,
    const uint8_t key[16],
    uint8_t* out,
    size_t cap,
    const uint8_t** inner,
    size_t* inner_len) {
    if(!link || !link->is_ell || !out || !inner || !inner_len) return false;
    if(link->apdu_len <= link->ell_hdr_len) return false;
    const uint8_t* payload = link->apdu + link->ell_hdr_len;
    size_t plen = link->apdu_len - link->ell_hdr_len;
    if(plen > cap) return false;

    if(link->ci == 0x8C || link->ci == 0x8E) {
        memcpy(out, payload, plen);
        *inner = out;
        *inner_len = plen;
        return true;
    }

    /* 0x8D, 0x8F: PayloadCRC(2) + at least the inner CI. */
    if(plen < 3) return false;
    if(link->ell_sec == 1) {
        if(!key) return false;
        uint8_t a[6] = {
            (uint8_t)link->id,
            (uint8_t)(link->id >> 8),
            (uint8_t)(link->id >> 16),
            (uint8_t)(link->id >> 24),
            link->version,
            link->medium,
        };
        uint8_t iv[16];
        wmbus_ell_build_iv(link->M, a, link->ell_cc, link->ell_sn, iv);
        wmbus_aes_ctr_xor(key, iv, payload, plen, out);
    } else if(link->ell_sec == 0) {
        memcpy(out, payload, plen);
    } else {
        return false; /* reserved security mode */
    }

    uint16_t want = (uint16_t)(out[0] | (out[1] << 8));
    if(wmbus_crc(out + 2, plen - 2) != want) return false;
    *inner = out + 2;
    *inner_len = plen - 2;
    return true;
}
