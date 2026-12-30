/* Qundis walk-by block (0D FF 5F, "WalkByDataSet"). */
#pragma once

#include "../../engine/driver.h"

/* The block's meter type, header byte 8. */
#define QUNDIS_WALKBY_HCA   0xB0
#define QUNDIS_WALKBY_HEAT  0xC0
#define QUNDIS_WALKBY_WATER 0xC1

#define QUNDIS_WALKBY_LEN     53
#define QUNDIS_WALKBY_B3_HEAT 0x10 /* byte 3 of some heat blocks, else 00 */

/* The fixed bytes of a block in clear, with any VIF its meter type has. */
static inline bool qundis_walkby_header_known(const uint8_t* b) {
    if(b[0] != 0x00 || b[1] != 0x82 || b[4] != 0x00) return false;
    if(b[8] == QUNDIS_WALKBY_HCA) return b[7] == 0x07 && b[9] == 0x6E;
    if(b[8] == QUNDIS_WALKBY_WATER)
        return b[3] == 0x00 && (b[7] == 0x07 || b[7] == 0x00) && b[9] == 0x13;
    return b[8] == QUNDIS_WALKBY_HEAT && (b[3] == 0x00 || b[3] == QUNDIS_WALKBY_B3_HEAT) &&
           b[7] == 0x07 && (b[9] == 0x05 || b[9] == 0x06 || b[9] == 0x0D || b[9] == 0x0E);
}

/* Write `title` and the OMS rows of `ctx`. A walk-by block of meter type
 * `type` with a known layout adds its readings and, after them, its monthly
 * logger, newest month first. Any other block adds nothing. */
size_t qundis_walkby_decode(
    const WmbusDecodeCtx* ctx,
    const char* title,
    uint8_t type,
    char* out,
    size_t cap);

/* The next two are in qundis_walkby_crypt.c.
 *
 * True when `link` (CI 78, no TPL header) carries a walk-by block encrypted
 * with the meter key. */
bool qundis_walkby_is_encrypted(const WmbusLinkFrame* link);

/* Copy the APDU of such a telegram to `out` (`cap` bytes, not overlapping)
 * with the block in clear, as qundis_walkby_decode reads it. False, with
 * `out` not to be used, when the key is wrong or a radio converter does not
 * say which meter it sends for. */
bool qundis_walkby_decrypt(
    const WmbusLinkFrame* link,
    const uint8_t key[16],
    uint8_t* out,
    size_t cap);
