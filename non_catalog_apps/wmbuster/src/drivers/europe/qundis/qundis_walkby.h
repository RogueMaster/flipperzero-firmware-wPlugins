/* Qundis walk-by block (0D FF 5F, "WalkByDataSet"). */
#pragma once

#include "../../engine/driver.h"

/* The block's meter type, header byte 8. */
#define QUNDIS_WALKBY_HCA   0xB0
#define QUNDIS_WALKBY_HEAT  0xC0
#define QUNDIS_WALKBY_WATER 0xC1

/* Write `title` and the OMS rows of `ctx`. A walk-by block of meter type
 * `type` with a known layout adds its readings and, after them, its monthly
 * logger, newest month first. Any other block adds nothing. */
size_t qundis_walkby_decode(
    const WmbusDecodeCtx* ctx,
    const char* title,
    uint8_t type,
    char* out,
    size_t cap);

/* True when `link` (CI 78, no TPL header) carries a walk-by block encrypted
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
