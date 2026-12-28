/* Shared helper for proprietary-tail drivers.
 *
 * A common pattern for European water/heat meters that ship custom
 * frame extensions: the front of the APDU is a normal OMS DIF/VIF
 * stream (parseable by `wmbus_app_render`) and the moment the parser
 * encounters DIF=0x0F or 0x1F it stops because the rest is
 * manufacturer-specific.
 *
 * Drivers in this category — bmeters/hydrodigit, engelmann/hydroclima,
 * misc/gwfwater, zenner/zenner0b, etc. — all want the same flow:
 *
 *     write title
 *     render OMS prefix up to (but not including) the 0F marker
 *     parse the trailer themselves and append rows
 *
 * `oms_split_emit(title, apdu, len, out, cap, &mfct, &mfct_len, &off)`
 * does the first two steps; the driver then appends its own rows. */

#pragma once

#include <stdint.h>
#include <stddef.h>

/* Index of the record (or 0x2F filler byte) after the one at `i`; `len`
 * when there is none: end of data, the manufacturer marker, a truncated
 * record or one that cannot be framed. */
size_t oms_split_next(const uint8_t* a, size_t len, size_t i);

/* Locate the manufacturer-specific marker (DIF 0x0F / 0x1F).
 * Returns the *index of the marker byte* or `len` if none found. Goes
 * record by record: 0x0F and 0x1F also occur as data (minute 15, day 31),
 * so the first such byte is not always the marker. */
size_t oms_split_find_mfct(const uint8_t* a, size_t len);

/* Write the driver title, walk the OMS prefix, and hand back a pointer
 * to the manufacturer-specific tail (caller free to ignore). All output
 * goes into `out[0..cap)`; the function returns the number of bytes
 * written. The split index is returned via `*mfct_off` (set to len when
 * absent). `apdu` is the record stream, as `WmbusDecodeCtx.apdu` holds
 * it: the TPL header after the CI byte is already split off
 * (`wmbus_engine_ctx_init`). */
size_t oms_split_emit(
    const char* title,
    const uint8_t* apdu,
    size_t apdu_len,
    char* out,
    size_t cap,
    const uint8_t** mfct_out,
    size_t* mfct_len_out,
    size_t* mfct_off_out);
